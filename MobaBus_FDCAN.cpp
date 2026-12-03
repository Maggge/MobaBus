/**
  MobaBus FDCAN interface (STM32G0)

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

#include "MobaBus_FDCAN.h"

#if MOBABUS_UNIVERSAL_BOARD

#include "MobaBus_Log.h"

/*
  Message RAM of FDCAN1 (RM0444, fixed layout on the STM32G0): 28 standard filters,
  8 extended filters, RX FIFO 0 and 1 with 3 elements each, TX event FIFO, 3 TX buffers.
  An element of the FIFOs and TX buffers is 18 words (room for 64 bytes of CAN FD data).
*/
#define CAN_RAM          SRAMCAN_BASE
#define CAN_RAM_SIZE     0x350
#define CAN_RAM_RXF0     (CAN_RAM + 0x0B0)
#define CAN_RAM_TXB      (CAN_RAM + 0x278)
#define CAN_ELEMENT      72

#define CAN_XTD          (1UL << 30)     //element word 0: extended id
#define CAN_RTR          (1UL << 29)
#define CAN_ID_MASK      0x1FFFFFFFUL

//bit timing: 16 time quanta, sample point at 75 % (the MCP2515 modules sample at 62.5 %)
#define CAN_TQ           16
#define CAN_TSEG1        11
#define CAN_TSEG2        4
#define CAN_SJW          4

#define CAN_LED_MS       30             //flash per message
#define CAN_SEND_WAIT_MS 3              //wait for a free TX buffer

static bool waitBit(volatile uint32_t &reg, uint32_t mask, bool set){
    uint32_t start = millis();
    while(((reg & mask) != 0) != set){
        if(millis() - start > 10) return false;
    }
    return true;
}

MobaBus_FDCAN::MobaBus_FDCAN(uint32_t bitrate, uint8_t ledPin) : bitrate(bitrate), ledPin(ledPin){
}

void MobaBus_FDCAN::led(bool on){
    if(ledPin == 255 || on == ledOn) return;
    ledOn = on;
    digitalWrite(ledPin, on ? LOW : HIGH);
}

bool MobaBus_FDCAN::begin(){
    if(ledPin != 255){
        pinMode(ledPin, OUTPUT_OPEN_DRAIN);
        ledOn = true;
        led(false);
    }
    uint32_t clock = HAL_RCC_GetPCLK1Freq();
    uint32_t prescaler = bitrate ? clock / (bitrate * CAN_TQ) : 0;
    if(prescaler < 1 || prescaler > 512 || prescaler * bitrate * CAN_TQ != clock){
        MOBABUS_SERIAL.print(F("FDCAN: bit rate not possible "));
        MOBABUS_SERIAL.println(bitrate);
        return false;
    }

    //clock: PCLK (64 MHz), pins PD0 = RX, PD1 = TX
    RCC->APBENR1 |= RCC_APBENR1_FDCANEN;
    (void)RCC->APBENR1;
    RCC->CCIPR2 = (RCC->CCIPR2 & ~RCC_CCIPR2_FDCANSEL) | RCC_FDCANCLKSOURCE_PCLK1;
    pin_function(PD_0, STM_PIN_DATA(STM_MODE_AF_PP, LL_GPIO_PULL_UP, GPIO_AF3_FDCAN1));
    pin_function(PD_1, STM_PIN_DATA(STM_MODE_AF_PP, LL_GPIO_PULL_NO, GPIO_AF3_FDCAN1));

    FDCAN_GlobalTypeDef *can = FDCAN1;
    //wake up, then the configuration mode
    can->CCCR &= ~FDCAN_CCCR_CSR;
    if(!waitBit(can->CCCR, FDCAN_CCCR_CSA, false)) return false;
    can->CCCR |= FDCAN_CCCR_INIT;
    if(!waitBit(can->CCCR, FDCAN_CCCR_INIT, true)){
        MOBABUS_SERIAL.println(F("FDCAN: no init mode"));
        return false;
    }
    can->CCCR |= FDCAN_CCCR_CCE;
    //classic CAN, automatic retransmission, no test or monitor mode
    can->CCCR &= ~(FDCAN_CCCR_FDOE | FDCAN_CCCR_BRSE | FDCAN_CCCR_TEST | FDCAN_CCCR_MON |
                   FDCAN_CCCR_ASM | FDCAN_CCCR_DAR | FDCAN_CCCR_PXHD);
    FDCAN_CONFIG->CKDIV = 0;
    can->NBTP = ((CAN_SJW - 1) << FDCAN_NBTP_NSJW_Pos) | ((prescaler - 1) << FDCAN_NBTP_NBRP_Pos) |
                ((CAN_TSEG1 - 1) << FDCAN_NBTP_NTSEG1_Pos) | ((CAN_TSEG2 - 1) << FDCAN_NBTP_NTSEG2_Pos);

    for(uint32_t a = CAN_RAM; a < CAN_RAM + CAN_RAM_SIZE; a += 4) *(volatile uint32_t *)a = 0;
    //no filter lists: extended frames into FIFO 0, standard and remote frames rejected,
    //FIFO 0 blocking (a full FIFO drops the new message and counts it)
    can->RXGFC = (2UL << FDCAN_RXGFC_ANFS_Pos) | (0UL << FDCAN_RXGFC_ANFE_Pos) |
                 FDCAN_RXGFC_RRFS | FDCAN_RXGFC_RRFE;
    can->XIDAM = CAN_ID_MASK;
    can->TXBC = 0;                  //TX FIFO: sent in the order of Send()
    can->IE = 0;
    can->IR = 0xFFFFFFFF;

    can->CCCR &= ~(FDCAN_CCCR_CCE | FDCAN_CCCR_INIT);
    if(!waitBit(can->CCCR, FDCAN_CCCR_INIT, false)) return false;
    started = true;
    MOBABUS_SERIAL.print(F("FDCAN: "));
    MOBABUS_SERIAL.print(bitrate / 1000);
    MOBABUS_SERIAL.println(F(" kbit/s"));
    return true;
}

void MobaBus_FDCAN::service(){
    FDCAN_GlobalTypeDef *can = FDCAN1;
    //bus off sets INIT; clearing it starts the recovery (128 x 11 recessive bits)
    if(can->CCCR & FDCAN_CCCR_INIT){
        busOffs++;
        can->CCCR &= ~FDCAN_CCCR_INIT;
    }
    if(ledPin == 255) return;
    uint32_t now = millis();
    if(can->PSR & (FDCAN_PSR_EP | FDCAN_PSR_BO)) led((now / 250) & 1);
    else led(now - ledAt < CAN_LED_MS);
}

bool MobaBus_FDCAN::Send(MobaDevType type, uint16_t target, uint8_t port, MobaCmd cmd, uint8_t len, uint8_t *data){
    if(!started) return false;
    uint32_t id;
    if(!MobaBus_canId(type, target, port, cmd, id) || len > 8) return false;
    FDCAN_GlobalTypeDef *can = FDCAN1;
    if(can->TXFQS & FDCAN_TXFQS_TFQF){
        //nobody acknowledges: do not wait in every loop
        if(can->PSR & (FDCAN_PSR_EP | FDCAN_PSR_BO)) return false;
        uint32_t start = millis();
        while(can->TXFQS & FDCAN_TXFQS_TFQF){
            if(millis() - start >= CAN_SEND_WAIT_MS) return false;
        }
    }
    uint32_t i = (can->TXFQS & FDCAN_TXFQS_TFQPI_Msk) >> FDCAN_TXFQS_TFQPI_Pos;
    volatile uint32_t *e = (volatile uint32_t *)(CAN_RAM_TXB + i * CAN_ELEMENT);
    uint8_t b[8] = {0};
    for(uint8_t n = 0; n < len; n++) b[n] = data[n];
    e[0] = CAN_XTD | id;
    e[1] = (uint32_t)len << 16;
    e[2] = b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    e[3] = b[4] | ((uint32_t)b[5] << 8) | ((uint32_t)b[6] << 16) | ((uint32_t)b[7] << 24);
    can->TXBAR = 1UL << i;
    ledAt = millis();
    return true;
}

bool MobaBus_FDCAN::Receive(MobaBus_Packet &pkg){
    if(!started) return false;
    service();
    FDCAN_GlobalTypeDef *can = FDCAN1;
    if(can->IR & FDCAN_IR_RF0L){
        lost++;
        can->IR = FDCAN_IR_RF0L;
    }
    while(true){
        uint32_t s = can->RXF0S;
        if((s & FDCAN_RXF0S_F0FL_Msk) == 0) return false;
        uint32_t g = (s & FDCAN_RXF0S_F0GI_Msk) >> FDCAN_RXF0S_F0GI_Pos;
        volatile uint32_t *e = (volatile uint32_t *)(CAN_RAM_RXF0 + g * CAN_ELEMENT);
        uint32_t r0 = e[0];
        uint8_t len = (e[1] >> 16) & 0x0F;
        if(len > 8) len = 8;
        uint32_t d0 = e[2], d1 = e[3];
        can->RXF0A = g;
        if(!(r0 & CAN_XTD) || (r0 & CAN_RTR)) continue;
        pkg.meta = MobaBus_canMeta(r0 & CAN_ID_MASK);
        pkg.len = len;
        for(uint8_t n = 0; n < 8; n++) pkg.data[n] = (n < 4 ? d0 >> (8 * n) : d1 >> (8 * (n - 4))) & 0xFF;
        ledAt = millis();
        return true;
    }
}

uint32_t MobaBus_FDCAN::lostMessages(){
    return lost;
}

uint16_t MobaBus_FDCAN::busOffCount(){
    return busOffs;
}

bool MobaBus_FDCAN::error(){
    return started && (FDCAN1->PSR & (FDCAN_PSR_EP | FDCAN_PSR_BO));
}

#endif
