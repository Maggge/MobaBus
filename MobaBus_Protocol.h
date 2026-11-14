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
    SET         = 0x02,
    INFO        = 0x03,
    //configuration variables (CVs) of a module, data: CV high, CV low (CV1 = 1), value
    CONFIG_WRITE = 0x04,
    CONFIG_READ  = 0x05,
    //answer: CV high, CV low, value, status (MobaCvStatus), sent with the address of the request
    CONFIG_INFO  = 0x06,
    //every module answers with ANNOUNCE: type id, channels, module slot, MobaBus version
    DISCOVER     = 0x07,
    ANNOUNCE     = 0x08,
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

    char busId = -1;

    uint8_t len = 0;

    uint8_t data[8];
};


#endif