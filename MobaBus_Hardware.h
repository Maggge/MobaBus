/**
  MobaBus hardware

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

#ifndef __MOBABUS_HARDWARE__
#define __MOBABUS_HARDWARE__

#include <Arduino.h>

/*
  MobaBus universal board (hardware/universal): STM32G0B1CBT6, CAN with FDCAN1, EEPROM
  AT24C64D at I2C2, 16 IOs on servo headers, expansion connector at I2C1.

  It is chosen by the board "Generic STM32G0B1CBTx" of STM32duino. -DMOBABUS_UNIVERSAL_BOARD=0
  turns it off for another board with this controller.
  The board then has:
    - the EEPROM on the board instead of the internal one (MobaBus_I2CEEPROM),
    - CAN with MobaBus_FDCAN instead of a MCP2515,
    - IO 1-16 of the universal sketch on the headers (MobaBus_BoardIO),
    - Status LED, CAN LED and Ident button,
    - the clock from the 8 MHz crystal, the DFU bootloader when Ident is held at reset.
*/
#ifndef MOBABUS_UNIVERSAL_BOARD
#if defined(ARDUINO_GENERIC_G0B1CBTX)
#define MOBABUS_UNIVERSAL_BOARD 1
#else
#define MOBABUS_UNIVERSAL_BOARD 0
#endif
#endif

#if MOBABUS_UNIVERSAL_BOARD
#define MOBABUS_BOARD_IOS       16
//LEDs from +5 V to the pin, the pin switches to GND (open drain)
#define MOBABUS_PIN_LED_STATUS  PC6
#define MOBABUS_PIN_LED_CAN     PC7
//to GND, internal pull-up
#define MOBABUS_PIN_IDENT       PC13
//expansion connector: I2C1 through the PCA9306 (5 V), INT (open drain, pull-up on the board), reserve
#define MOBABUS_PIN_SDA         PB7
#define MOBABUS_PIN_SCL         PB6
#define MOBABUS_PIN_EXP_INT     PB12
#define MOBABUS_PIN_EXP_RES     PB2
//EEPROM AT24C64D at I2C2
#define MOBABUS_PIN_EE_SDA      PB11
#define MOBABUS_PIN_EE_SCL      PB10
#define MOBABUS_EEPROM_I2C      0x50
#endif

#endif
