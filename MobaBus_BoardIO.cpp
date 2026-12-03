/**
  MobaBus universal board: IOs and board functions

  © 2026, Markus Mair. All rights reserved.

  This file is part of the MobaBus Project

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "MobaBus_BoardIO.h"

#if MOBABUS_UNIVERSAL_BOARD

#if !defined(USBD_USE_CDC) || defined(DISABLE_GENERIC_SERIALUSB)
//the log goes to Serial: without USB it is USART4 on PA0/PA1, that is IO 1 and 2
#error "Universal board: choose USB support CDC (generic 'Serial' supersede U(S)ART), FQBN option usb=CDCgen"
#endif

//IO n of the board = index n - 1, see hardware/universal/README.md
static const uint32_t ioPin[MOBABUS_BOARD_IOS] = {
    PA0, PA1, PA2, PA3, PB15, PA6, PA7, PB0, PB1, PB3, PB4, PB5, PB8, PB9, PB13, PB14};
//with the timer channel the board uses, one channel per IO
static const uint32_t ioPwm[MOBABUS_BOARD_IOS] = {
    PA0, PA1, PA2, PA3, PB15_ALT2, PA6_ALT1, PA7_ALT3, PB0_ALT1, PB1_ALT1, PB3, PB4, PB5, PB8, PB9, PB13, PB14_ALT1};

enum : uint8_t { IO_FREE, IO_GPIO, IO_PWM, IO_INPUT };

MobaBus_BoardIO::MobaBus_BoardIO(){
    memset(mode, IO_FREE, sizeof(mode));
}

uint32_t MobaBus_BoardIO::pin(uint8_t channel){
    return channel < MOBABUS_BOARD_IOS ? ioPin[channel] : NUM_DIGITAL_PINS;
}

uint32_t MobaBus_BoardIO::pwmPin(uint8_t channel){
    return channel < MOBABUS_BOARD_IOS ? ioPwm[channel] : NUM_DIGITAL_PINS;
}

void MobaBus_BoardIO::release(uint8_t channel){
    if(channel >= MOBABUS_BOARD_IOS) return;
    //pinMode() with the timer pin stops the PWM of this channel (with the plain pin name it
    //would stop the first timer of the pin, eg. TIM3_CH1 of PA6 instead of TIM16)
    pinMode(ioPwm[channel], INPUT);
    mode[channel] = IO_FREE;
}

void MobaBus_BoardIO::setChannel(uint8_t channel, uint16_t value, bool inverted){
    if(channel >= MOBABUS_BOARD_IOS) return;
    if(value > 4095) value = 4095;
    //share of the time the pin pulls the LED to GND
    uint32_t on = inverted ? 4095 - value : value;
    uint32_t p = ioPwm[channel];
    if(on == 0 || on == 4095){
        //the level first: the pin must not pull to GND for a moment when it becomes an output
        digitalWrite(p, on ? LOW : HIGH);
        if(mode[channel] != IO_GPIO){
            pinMode(p, OUTPUT_OPEN_DRAIN);
            mode[channel] = IO_GPIO;
        }
        return;
    }
    PinName pn = digitalPinToPinName(p);
    TIM_TypeDef *tim = (TIM_TypeDef *)pinmap_peripheral(pn, PinMap_TIM);
    uint32_t timChannel = STM_PIN_CHANNEL(pinmap_function(pn, PinMap_TIM));
    if(tim == NULL || timChannel < 1 || timChannel > 4) return;
    if(mode[channel] != IO_PWM){
        //timer, channel and pin function by STM32duino, then open drain without pull-up
        analogWrite(p, 128);
        GPIO_TypeDef *port = get_GPIO_Port(STM_PORT(pn));
        LL_GPIO_SetPinOutputType(port, STM_LL_GPIO_PIN(pn), LL_GPIO_OUTPUT_OPENDRAIN);
        LL_GPIO_SetPinPull(port, STM_LL_GPIO_PIN(pn), LL_GPIO_PULL_NO);
        mode[channel] = IO_PWM;
    }
    //PWM mode 1: the output is high (released) while the counter is below CCR. A complementary
    //output alone (PB13 = TIM1_CH1N) follows the same reference, not its inverse.
    uint32_t period = tim->ARR + 1;
    uint32_t ccr = period - (uint32_t)(((uint64_t)period * on) / 4096);
    (&tim->CCR1)[timChannel - 1] = ccr;
}

void MobaBus_BoardIO::beginInput(uint8_t channel, bool pullUp){
    if(channel >= MOBABUS_BOARD_IOS) return;
    pinMode(ioPwm[channel], pullUp ? INPUT_PULLUP : INPUT);
    mode[channel] = IO_INPUT;
}

uint16_t MobaBus_BoardIO::readInputs(){
    uint16_t v = 0;
    for(uint8_t i = 0; i < MOBABUS_BOARD_IOS; i++){
        if(mode[i] == IO_INPUT && digitalRead(ioPin[i])) v |= 1 << i;
    }
    return v;
}

uint32_t MobaBus_chipId(){
    uint32_t h = 2166136261UL;
    uint32_t w[3] = {HAL_GetUIDw0(), HAL_GetUIDw1(), HAL_GetUIDw2()};
    for(uint8_t i = 0; i < 12; i++){
        h ^= (w[i / 4] >> (8 * (i % 4))) & 0xFF;
        h *= 16777619UL;
    }
    return h;
}

/*
  Clock and bootloader. SystemClock_Config() of the variant (HSI) is replaced:
    - SYSCLK 64 MHz from the 8 MHz crystal (exact CAN bit timing), HSI if it does not start;
    - USB from HSI48, trimmed by the CRS to the USB start of frame;
    - FDCAN from PCLK (64 MHz).
  Before that the Ident button is read: held at reset (or power on), the controller starts
  the DFU bootloader in its system memory. Flash with dfu-util or STM32CubeProgrammer then.
*/
static bool crystal = false;

bool MobaBus_clockFromCrystal(){
    return crystal;
}

#define SYSTEM_MEMORY 0x1FFF0000UL

static void startBootloader(){
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL = 0;
    __disable_irq();
    for(uint8_t i = 0; i < sizeof(NVIC->ICER) / sizeof(NVIC->ICER[0]); i++){
        NVIC->ICER[i] = 0xFFFFFFFF;
        NVIC->ICPR[i] = 0xFFFFFFFF;
    }
    //system memory at address 0, its vector table
    RCC->APBENR2 |= RCC_APBENR2_SYSCFGEN;
    (void)RCC->APBENR2;
    SYSCFG->CFGR1 = (SYSCFG->CFGR1 & ~SYSCFG_CFGR1_MEM_MODE) | SYSCFG_CFGR1_MEM_MODE_0;
    SCB->VTOR = SYSTEM_MEMORY;
    __DSB();
    __ISB();
    uint32_t sp = *(volatile uint32_t *)SYSTEM_MEMORY;
    void (*boot)(void) = (void (*)(void))(*(volatile uint32_t *)(SYSTEM_MEMORY + 4));
    __enable_irq();
    __set_MSP(sp);
    boot();
    while(true){}
}

static bool identHeld(){
    //PC13 as input with pull-up, at this point the clock is HSI 16 MHz
    RCC->IOPENR |= RCC_IOPENR_GPIOCEN;
    (void)RCC->IOPENR;
    uint32_t moder = GPIOC->MODER, pupdr = GPIOC->PUPDR;
    GPIOC->PUPDR = (pupdr & ~(3UL << 26)) | (1UL << 26);
    GPIOC->MODER = moder & ~(3UL << 26);
    uint8_t low = 0;
    for(uint8_t i = 0; i < 20; i++){
        for(volatile uint16_t d = 0; d < 800; d++){}      //about 0.5 ms
        if(!(GPIOC->IDR & (1UL << 13))) low++;
    }
    GPIOC->MODER = moder;
    GPIOC->PUPDR = pupdr;
    return low == 20;
}

extern "C" void SystemClock_Config(void){
    if(identHeld()) startBootloader();

    RCC_OscInitTypeDef osc = {};
    RCC_ClkInitTypeDef clk = {};
    RCC_PeriphCLKInitTypeDef periph = {};

    HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1);

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_HSI48;
    osc.HSEState = RCC_HSE_ON;
    osc.HSIState = RCC_HSI_ON;
    osc.HSIDiv = RCC_HSI_DIV1;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.HSI48State = RCC_HSI48_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = RCC_PLLM_DIV1;
    osc.PLL.PLLN = 16;                  //8 MHz * 16 = 128 MHz
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = RCC_PLLQ_DIV2;
    osc.PLL.PLLR = RCC_PLLR_DIV2;       //64 MHz
    crystal = HAL_RCC_OscConfig(&osc) == HAL_OK;
    if(!crystal){
        osc.HSEState = RCC_HSE_OFF;
        osc.PLL.PLLSource = RCC_PLLSOURCE_HSI;
        osc.PLL.PLLN = 8;               //16 MHz * 8 = 128 MHz
        if(HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();
    }

    clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;
    if(HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK) Error_Handler();

    periph.PeriphClockSelection = RCC_PERIPHCLK_USB | RCC_PERIPHCLK_FDCAN;
    periph.UsbClockSelection = RCC_USBCLKSOURCE_HSI48;
    periph.FdcanClockSelection = RCC_FDCANCLKSOURCE_PCLK1;
    if(HAL_RCCEx_PeriphCLKConfig(&periph) != HAL_OK) Error_Handler();

    RCC_CRSInitTypeDef crs = {};
    __HAL_RCC_CRS_CLK_ENABLE();
    crs.Prescaler = RCC_CRS_SYNC_DIV1;
    crs.Source = RCC_CRS_SYNC_SOURCE_USB;
    crs.Polarity = RCC_CRS_SYNC_POLARITY_RISING;
    crs.ReloadValue = __HAL_RCC_CRS_RELOADVALUE_CALCULATE(48000000, 1000);
    crs.ErrorLimitValue = RCC_CRS_ERRORLIMIT_DEFAULT;
    crs.HSI48CalibrationValue = RCC_CRS_HSI48CALIBRATION_DEFAULT;
    HAL_RCCEx_CRSConfig(&crs);
}

#endif
