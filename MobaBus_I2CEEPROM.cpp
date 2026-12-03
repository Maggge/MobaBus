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

#include "MobaBus_I2CEEPROM.h"

#if MOBABUS_UNIVERSAL_BOARD

#include "MobaBus_Log.h"

#define EE_PAGE 32
//bytes per write: STM32duino sends at most 32 bytes per transfer, 2 of them are the address
#define EE_CHUNK 16
//write cycle time of the AT24C64D
#define EE_WRITE_US 5000

MobaBus_I2CEEPROM mobaBusEEPROM(MOBABUS_PIN_EE_SDA, MOBABUS_PIN_EE_SCL, MOBABUS_EEPROM_I2C);

MobaBus_I2CEEPROM::MobaBus_I2CEEPROM(uint32_t sda, uint32_t scl, uint8_t i2cAddress)
    : wire(sda, scl), i2cAddress(i2cAddress){
    memset(data, 0xFF, sizeof(data));
    memset(dirty, 0, sizeof(dirty));
}

bool MobaBus_I2CEEPROM::begin(){
    if(state == 0) load();
    return state > 0;
}

bool MobaBus_I2CEEPROM::present(){
    return begin();
}

void MobaBus_I2CEEPROM::load(){
    state = -1;
    wire.begin();
    wire.setClock(400000);
    for(uint16_t a = 0; a < MOBABUS_EEPROM_MIRROR; a += EE_PAGE){
        wire.beginTransmission(i2cAddress);
        wire.write((uint8_t)(a >> 8));
        wire.write((uint8_t)a);
        if(wire.endTransmission(false) != 0 ||
           wire.requestFrom(i2cAddress, (uint8_t)EE_PAGE) != EE_PAGE){
            if(a == 0){
                MOBABUS_SERIAL.println(F("EEPROM: no answer, the settings are not kept"));
                return;
            }
            //a later block failed: keep the bytes read so far, the rest stays erased
            MOBABUS_SERIAL.print(F("EEPROM: read failed at "));
            MOBABUS_SERIAL.println(a);
            break;
        }
        for(uint8_t i = 0; i < EE_PAGE; i++) data[a + i] = wire.read();
    }
    state = 1;
}

uint8_t MobaBus_I2CEEPROM::read(int idx){
    if(state == 0) load();
    if(idx < 0 || idx >= MOBABUS_EEPROM_MIRROR) return 0xFF;
    return data[idx];
}

void MobaBus_I2CEEPROM::write(int idx, uint8_t value){
    update(idx, value);
}

void MobaBus_I2CEEPROM::update(int idx, uint8_t value){
    if(state == 0) load();
    if(idx < 0 || idx >= MOBABUS_EEPROM_MIRROR || data[idx] == value) return;
    data[idx] = value;
    if(state < 0) return;           //no chip, the RAM copy only
    uint8_t bit = 1 << (idx & 7);
    if(!(dirty[idx >> 3] & bit)){
        dirty[idx >> 3] |= bit;
        dirtyCount++;
    }
}

uint16_t MobaBus_I2CEEPROM::length(){
    return MOBABUS_EEPROM_MIRROR;
}

uint16_t MobaBus_I2CEEPROM::pending(){
    return dirtyCount;
}

bool MobaBus_I2CEEPROM::writeChunk(){
    //first changed byte from the cursor on, the search goes round once
    uint16_t a = cursor;
    for(uint16_t n = 0; n < MOBABUS_EEPROM_MIRROR; n++, a = (a + 1) % MOBABUS_EEPROM_MIRROR){
        if(!(a & 7) && dirty[a >> 3] == 0 && n + 8 <= MOBABUS_EEPROM_MIRROR){
            //8 clean bytes at once
            n += 7;
            a += 7;
            continue;
        }
        if(dirty[a >> 3] & (1 << (a & 7))) break;
    }
    //up to the last changed byte in this page, at most EE_CHUNK bytes
    uint16_t pageEnd = (a & ~(EE_PAGE - 1)) + EE_PAGE;
    uint16_t limit = a + EE_CHUNK < pageEnd ? a + EE_CHUNK : pageEnd;
    uint16_t end = a + 1;
    for(uint16_t i = a + 1; i < limit; i++){
        if(dirty[i >> 3] & (1 << (i & 7))) end = i + 1;
    }
    wire.beginTransmission(i2cAddress);
    wire.write((uint8_t)(a >> 8));
    wire.write((uint8_t)a);
    for(uint16_t i = a; i < end; i++) wire.write(data[i]);
    writeAt = micros();
    writing = true;
    //NACK: the chip is still busy or gone, the bytes stay changed and are tried again
    if(wire.endTransmission() != 0) return false;
    for(uint16_t i = a; i < end; i++){
        uint8_t bit = 1 << (i & 7);
        if(dirty[i >> 3] & bit){
            dirty[i >> 3] &= ~bit;
            dirtyCount--;
        }
    }
    cursor = end % MOBABUS_EEPROM_MIRROR;
    return true;
}

void MobaBus_I2CEEPROM::loop(){
    if(dirtyCount == 0) return;
    if(writing && micros() - writeAt < EE_WRITE_US) return;
    writing = false;
    writeChunk();
}

void MobaBus_I2CEEPROM::flush(){
    //each page part is tried up to about 5 times (a missing chip must not hang the reset)
    uint16_t tries = dirtyCount * 5 + 5;
    while(dirtyCount > 0 && tries-- > 0){
        while(writing && micros() - writeAt < EE_WRITE_US){}
        writing = false;
        writeChunk();
    }
    while(writing && micros() - writeAt < EE_WRITE_US){}
    writing = false;
}

#endif
