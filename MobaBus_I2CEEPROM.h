/**
  MobaBus I2C EEPROM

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

#ifndef __MOBABUS_I2CEEPROM__
#define __MOBABUS_I2CEEPROM__

#include "MobaBus_Hardware.h"

#if MOBABUS_UNIVERSAL_BOARD

#include <Wire.h>

//bytes of the EEPROM the library uses (MobaBus about 800, the universal configuration 210)
#ifndef MOBABUS_EEPROM_MIRROR
#define MOBABUS_EEPROM_MIRROR 2048
#endif

/**
 * 24C32/24C64 EEPROM (2 address bytes, 32 byte pages) with the interface of the Arduino EEPROM.
 * The first MOBABUS_EEPROM_MIRROR bytes are read into the RAM at the first access, reads come
 * from there. Changed bytes are written in the background by loop(), one page part at a time
 * (a page write takes up to 5 ms, the loop does not wait for it).
 * Without the chip the RAM copy works for this run, nothing is kept.
 */
class MobaBus_I2CEEPROM{
private:
    TwoWire wire;
    uint8_t i2cAddress;
    uint8_t data[MOBABUS_EEPROM_MIRROR];
    uint8_t dirty[MOBABUS_EEPROM_MIRROR / 8];
    uint16_t dirtyCount = 0;
    uint16_t cursor = 0;            //next byte to look at for a write
    int8_t state = 0;               //0 = not read yet, 1 = chip found, -1 = no chip
    uint32_t writeAt = 0;           //micros() of the last page write
    bool writing = false;
    void load();
    bool writeChunk();
public:
    MobaBus_I2CEEPROM(uint32_t sda, uint32_t scl, uint8_t i2cAddress);

    //reads the EEPROM into the RAM, called by the first access
    bool begin();
    //true if the chip answered at begin()
    bool present();

    uint8_t read(int idx);
    void write(int idx, uint8_t value);
    void update(int idx, uint8_t value);
    uint16_t length();

    template<class T> T &get(int idx, T &t){
        uint8_t *p = (uint8_t *)&t;
        for(size_t i = 0; i < sizeof(T); i++) p[i] = read(idx + i);
        return t;
    }
    template<class T> const T &put(int idx, const T &t){
        const uint8_t *p = (const uint8_t *)&t;
        for(size_t i = 0; i < sizeof(T); i++) update(idx + i, p[i]);
        return t;
    }

    //writes one part of a page if one waits and the chip is ready
    void loop();
    //writes everything that waits, blocks (up to about 5 ms per page part)
    void flush();
    //bytes that still wait for their write
    uint16_t pending();
};

extern MobaBus_I2CEEPROM mobaBusEEPROM;

#endif
#endif
