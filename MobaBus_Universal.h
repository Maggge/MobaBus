/**
  MobaBus universal board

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

#ifndef __MOBABUS_UNIVERSAL__
#define __MOBABUS_UNIVERSAL__

#include "MobaBus.h"
#include "MobaBus_LightOutput.h"
#include "MobaBus_PCA9685.h"
#include "MobaBus_MCP23017.h"
#include "MobaBus_BoardIO.h"

/*
  One sketch for every board: which function hangs on which IO is configured over the bus
  (MobaBus page of the MobaStation web interface) and kept in the EEPROM. The board is
  chosen with its board id (BOARD_READ/BOARD_WRITE), the modules then work like the ones
  of a sketch: accessory or feedback address, CVs, state.

  IOs: Arduino pin number (Nano: D3-D9, A0-A3 = 14-17, A6/A7 = 20/21 inputs only),
       on the universal board (STM32) IO 1-16 of the headers, all with PWM, input and servo,
       channel n of the PCA9685 at 0x40 = 100 + n, at 0x41 = 116 + n,
       pin n of the MCP23017 at 0x20 = 132 + n, at 0x21 = 148 + n (n 0-7 = GPA0-7, 8-15 = GPB0-7).
  A PCA9685 runs either for lights (1 kHz) or for servos (50 Hz), see register 1/2.
  A MCP23017 pin is a digital input or output (no PWM, no servo), GPA7/GPB7 outputs only.

  Registers:
    0       write 1 = take the configuration (store, build the modules again),
            read = status of the last take (MobaBoardStatus)
    1, 2    mode of the PCA9685 at 0x40 / 0x41: 0 lights, 1 servos
    3       found I2C chips, bit 0/1 = PCA9685 0x40/0x41, bit 2/3 = MCP23017 0x20/0x21 (read only)
    4       number of slots (read only): 16 on a Nano, 32 on the universal board
    5       version of the configuration (read only): 2 = abilities from register 1024 on
            (version 1 had them from 256, which the slots of 32 functions would overlap)
    6       slot of the last error, 255 = none (read only)
    7       free RAM of the module pool in % (read only)
    8       hardware (read only): 0 = Arduino pins (Nano), 1 = universal board with IO 1-16
    9       identify: write n = the Status LED blinks for n seconds (0 = stop), read = seconds
            left; universal board only
    16 + slot * 13 + n   slot configuration (slot 0..31: up to register 431):
            n = 0 function (MobaUniFunction), 1..8 IOs (255 = none), 9 parameter 1,
            10 parameter 2, 11/12 address low/high
            house: parameter 1 bit i = IO i is a TV room, parameter 2 bit 0 = IO 1 is the permanent light
            sensor: parameter 2 bit 0 = no pull-up
    1024 + IO   abilities of the IO (UNI_CAP_*, read only), 0 = not usable

  Limits: 16 functions on a Nano, 32 on the universal board. Servos on pins of the board: at most
  12 (the Servo library has 12 channels), a 13th is refused with BOARD_SERVOS; more servos go
  on a PCA9685 in servo mode (2 boards = 32 servos).
*/

#define UNI_SLOTS MAX_MODULES
#define UNI_IOS 8
#define UNI_SLOT_REGS 13
#define UNI_REG_SLOTS 16
#define UNI_REG_CAPS 1024
#define UNI_PCA_IO 100          //first IO of the PCA9685 at 0x40, 116 = 0x41
#define UNI_PCA_BOARDS 2
#define UNI_MCP_IO 132          //first IO of the MCP23017 at 0x20, 148 = 0x21
#define UNI_MCP_CHIPS 2
#define UNI_CHIPS (UNI_PCA_BOARDS + UNI_MCP_CHIPS)     //16 IOs each from UNI_PCA_IO on
#define UNI_IO_NONE 255
#define UNI_VERSION 2
#define UNI_HW_ARDUINO 0
#define UNI_HW_BOARD 1          //universal board, IO 1-16

#ifndef UNI_POOL_SIZE
#if MOBABUS_UNIVERSAL_BOARD
//RAM for 32 modules of any kind
#define UNI_POOL_SIZE 16384
#else
//RAM for the modules: 16 LEDs (40 bytes each) or 2 houses (145) + 6 candles (56),
//output 33, flashing light 53, servo 46, sensor 73 bytes on a Nano
#define UNI_POOL_SIZE 640
#endif
#endif

#define UNI_CAP_IN      0x01
#define UNI_CAP_OUT     0x02
#define UNI_CAP_PWM     0x04
#define UNI_CAP_SERVO   0x08
#define UNI_CAP_ANALOG  0x10    //analog input only (A6/A7 of the Nano)

enum MobaUniFunction : uint8_t {
    UNI_NONE      = 0,
    UNI_DIGITAL   = 1,      //MobaBus_Output, 1 IO
    UNI_LED       = 2,      //MobaBus_Light, 1 PWM IO
    UNI_CANDLE    = 3,      //MobaBus_Flicker candle, 1 PWM IO
    UNI_FIRE      = 4,      //MobaBus_Flicker fire, 1-2 PWM IOs
    UNI_BLINK     = 5,      //MobaBus_Blink, 1 IO
    UNI_ALTERNATE = 6,      //MobaBus_Blink alternately, 2 IOs
    UNI_HOUSE     = 7,      //MobaBus_House, 1-8 IOs
    UNI_SERVO     = 8,      //MobaBus_Servo, pin or PCA9685 in servo mode
    UNI_SENSOR    = 9,      //MobaBus_Sensor (feedback module), 1-8 inputs
};
#define UNI_FUNCTIONS 10

class MobaBus_Universal : public MobaBus_Board{
private:
    MobaBus &bus;
    int16_t storage = -1;               //EEPROM of the configuration
    MobaBus_PCA9685 pca[UNI_PCA_BOARDS];
    MobaBus_MCP23017 mcp[UNI_MCP_CHIPS];
    uint8_t chipsFound = 0;             //register 3
#ifdef __AVR__
    uint8_t pool[UNI_POOL_SIZE];
#else
    alignas(8) uint8_t pool[UNI_POOL_SIZE];
#endif
    uint16_t poolUsed = 0;
    uint8_t active[UNI_SLOTS];          //function of the built modules
    uint32_t pinsUsed = 0;              //Arduino pins of the built modules
    uint32_t reserved = 0;              //pins of the sketch (CAN, I2C, serial)
    uint8_t status = BOARD_OK;
    uint8_t errorSlot = 255;
#if MOBABUS_UNIVERSAL_BOARD
    MobaBus_BoardIO boardIO;
    uint32_t identUntil = 0;            //millis() until the Status LED blinks for identify
    bool identifying = false;
    bool ledOn = false;
    bool buttonDown = false;            //debounced Ident button
    bool buttonRaw = false;
    uint32_t buttonChange = 0;
    uint32_t buttonSince = 0;
    bool identFlag = false;             //send MOBABUS_BOARD_IDENT with the next announce
    void led(bool on);
    void factoryReset();
#endif

    uint8_t slotByte(uint8_t slot, uint8_t n) __attribute__((noinline));
    uint8_t ioCount(uint8_t slot);
    void *alloc(size_t size);
    MobaBus_LightOutput output(uint8_t io) __attribute__((noinline));
    MobaBus_Module *create(uint8_t slot, uint8_t function) __attribute__((noinline));
    uint8_t check(uint8_t slot, uint8_t function, uint32_t &pins, uint16_t *channels, bool timer1Free) __attribute__((noinline));
    void teardown();
    void initStorage();
    uint8_t readReg(uint16_t reg, uint8_t &value);
    uint8_t writeReg(uint16_t reg, uint8_t value);
public:
    MobaBus_Universal(MobaBus &bus);
    //call after mobaBus.begin(), needs MobaBus with EEPROM
    void begin();
    //a pin the sketch uses for something else, it is not offered as IO
    void reservePin(uint8_t pin);
    //abilities of an IO (UNI_CAP_*)
    uint8_t capabilities(uint8_t io);
    /**
     * Build the modules from the stored configuration again
     * @return MobaBoardStatus of the first slot that could not be built, the others are built
     */
    uint8_t rebuild();

    void announceBoard() override;
    void boardPkg(MobaBus_Packet *pkg) override;
    //universal board: Status LED and Ident button
    void boardLoop() override;
};

#endif
