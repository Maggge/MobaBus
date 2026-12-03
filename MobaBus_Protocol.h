/**
  MobaBus Protocol

  © 2021, Markus Mair. All rights reserved.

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

#ifndef __MobaProtocol__
#define __MobaProtocol__

#include <Arduino.h>
#include "MobaBus_Hardware.h"

/**
 * Fast pin read for pins that are read in every loop (programming button, CAN interrupt):
 * digitalRead() looks the pin up in three tables every time (~3 us on the Mega).
 */
struct MobaBus_FastPin{
#ifdef __AVR__
    volatile uint8_t *reg = NULL;
    uint8_t mask = 0;
    void attach(uint8_t pin){ reg = portInputRegister(digitalPinToPort(pin)); mask = digitalPinToBitMask(pin); }
    bool read(){ return (*reg & mask) != 0; }
#else
    uint8_t pin = 0;
    void attach(uint8_t p){ pin = p; }
    bool read(){ return digitalRead(pin) == HIGH; }
#endif
};

enum MobaDevType{
    ALL         = 0x00,
    BOOSTER     = 0x01,
    ACCESSORIE  = 0x02,
    FEEDBACK    = 0x03,
};

enum MobaCmd{
    GET         = 0x01,
    //the STM32 HAL has a global SET (FlagStatus), so the library says MOBA_SET
    MOBA_SET    = 0x02,
#if !defined(ARDUINO_ARCH_STM32)
    SET         = MOBA_SET,     //the old name, not on the STM32 (there SET is 1 = GET)
#endif
    INFO        = 0x03,
    //configuration variables (CVs) of a module, data: CV high, CV low (CV1 = 1), value
    CONFIG_WRITE = 0x04,
    CONFIG_READ  = 0x05,
    //answer: CV high, CV low, value, status (MobaCvStatus), sent with the address of the request
    CONFIG_INFO  = 0x06,
    //every module answers with ANNOUNCE: type id, channels, module slot, MobaBus version,
    //board id high, board id low, flags (MOBABUS_ANNOUNCE_*)
    DISCOVER     = 0x07,
    ANNOUNCE     = 0x08,
    //configuration of a board (MobaBus_Universal), the board is chosen with its board id:
    //BOARD_ANNOUNCE answer to DISCOVER: board id hi, lo, version, slots built, slots configured,
    //slots, pool free %, flags (MOBABUS_BOARD_*)
    BOARD_ANNOUNCE = 0x09,
    //BOARD_READ   board id hi, lo, register hi, lo, count (1..3)
    BOARD_READ   = 0x0A,
    //BOARD_WRITE  board id hi, lo, register hi, lo, values (1..4)
    BOARD_WRITE  = 0x0B,
    //BOARD_INFO   board id hi, lo, register hi, lo, status (MobaBoardStatus), values (up to 3)
    BOARD_INFO   = 0x0C,
};

//flags of ANNOUNCE
#define MOBABUS_ANNOUNCE_SKETCH_ADDRESS 0x01    //the address comes from the sketch
#define MOBABUS_ANNOUNCE_CONFIGURABLE   0x02    //module of a MobaBus_Universal board
#define MOBABUS_ANNOUNCE_NEW_ID         0x04    //the board id was used twice, the board took a new one
//flags of BOARD_ANNOUNCE (last byte)
#define MOBABUS_BOARD_NEW_ID            0x01
#define MOBABUS_BOARD_IDENT             0x02    //the Ident button of the board was pressed

enum MobaBoardStatus{
    BOARD_OK          = 0,
    BOARD_UNKNOWN     = 1,  //no such register
    BOARD_READONLY    = 2,
    BOARD_INVALID     = 3,  //value out of range
    BOARD_POOL_FULL   = 4,  //the modules do not fit into the RAM of the board
    BOARD_IO_TWICE    = 5,  //an IO is used twice
    BOARD_IO_UNSUITED = 6,  //the IO cannot do this (eg. no PWM for a candle)
    BOARD_IO_COUNT    = 7,  //too few or too many IOs for the function
    BOARD_TIMER       = 8,  //servo on a pin: no PWM on pins 9 and 10 (timer 1)
    BOARD_SERVOS      = 9,  //more servos on pins than the Servo library has (12), use a PCA9685
};

enum MobaCvStatus{
    CV_OK       = 0,
    CV_UNKNOWN  = 1,    //the module has no such CV
    CV_READONLY = 2,
    CV_INVALID  = 3,    //value out of range
};

//CV7 of every module, increased when the CVs change
#define MOBABUS_VERSION 2
//CV8: NMRA manufacturer id 13 = public domain and do-it-yourself decoders
#define MOBABUS_MANUFACTURER 13

struct MobaBus_Meta{
    MobaDevType type;

    uint16_t address;

    uint8_t port;

    MobaCmd cmd;
};

struct MobaBus_Packet
{
    MobaBus_Meta meta;

    int8_t busId = -1;      //char is unsigned on ARM

    uint8_t len = 0;

    uint8_t data[8];
};

/**
 * 29 bit CAN id of a packet: type (4 bits), target (14), port (7), cmd (4)
 * @return false if a field is out of range
 */
inline bool MobaBus_canId(MobaDevType type, uint16_t target, uint8_t port, MobaCmd cmd, uint32_t &id){
    if((uint32_t)type > 0x0F || target > 0x3FFF || port > 0x7F || (uint32_t)cmd > 0x0F) return false;
    id = ((uint32_t)type << 25) | ((uint32_t)target << 11) | ((uint32_t)port << 4) | (uint32_t)cmd;
    return true;
}

inline MobaBus_Meta MobaBus_canMeta(uint32_t id){
    MobaBus_Meta m;
    m.type = (MobaDevType)((id >> 25) & 0x0F);
    m.address = (id >> 11) & 0x3FFF;
    m.port = (id >> 4) & 0x7F;
    m.cmd = (MobaCmd)(id & 0x0F);
    return m;
}



#endif