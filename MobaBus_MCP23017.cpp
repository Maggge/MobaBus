/**
  MobaBus MCP23017 I/O expander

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

#include "MobaBus_MCP23017.h"

//registers with IOCON.BANK = 0: port A and B next to each other, the address
//increments after each byte, so one access writes or reads both ports
#define MCP_IODIR   0x00
#define MCP_IOCON   0x0A
#define MCP_GPPU    0x0C
#define MCP_GPIO    0x12
#define MCP_OLAT    0x14

#define MCP_READ_INTERVAL 2

MobaBus_MCP23017::MobaBus_MCP23017(uint8_t i2cAddress){
    this->i2cAddress = i2cAddress;
}

void MobaBus_MCP23017::write16(uint8_t reg, uint16_t value){
    Wire.beginTransmission(i2cAddress);
    Wire.write(reg);
    Wire.write(value & 0xFF);
    Wire.write(value >> 8);
    Wire.endTransmission();
}

bool MobaBus_MCP23017::read16(uint8_t reg, uint16_t &value){
    Wire.beginTransmission(i2cAddress);
    Wire.write(reg);
    if(Wire.endTransmission(false) != 0) return false;
    if(Wire.requestFrom(i2cAddress, (uint8_t)2) != 2) return false;
    value = Wire.read();
    value |= (uint16_t)Wire.read() << 8;
    return true;
}

bool MobaBus_MCP23017::present(){
    Wire.begin();
#ifdef WIRE_HAS_TIMEOUT
    //no chip and no pull-ups: the bus must not hang
    Wire.setWireTimeout(25000, true);
#endif
    Wire.beginTransmission(i2cAddress);
    return Wire.endTransmission() == 0;
}

void MobaBus_MCP23017::begin(){
    if(started) return;
    started = true;
    Wire.begin();
    Wire.setClock(400000);
#ifdef WIRE_HAS_TIMEOUT
    Wire.setWireTimeout(25000, true);
#endif
    //BANK 0, sequential addressing (the power on state, written for a chip that ran before)
    Wire.beginTransmission(i2cAddress);
    Wire.write(MCP_IOCON);
    Wire.write(0);
    Wire.endTransmission();
    //levels first, then the direction: an output starts with its level, no glitch
    write16(MCP_OLAT, latch);
    write16(MCP_GPPU, pullUps);
    write16(MCP_IODIR, dir);
}

void MobaBus_MCP23017::reset(){
    dir = 0xFFFF;
    pullUps = 0;
    latch = 0;
    haveInputs = false;
    started = false;
    begin();
}

void MobaBus_MCP23017::pinMode(uint8_t pin, uint8_t mode){
    if(pin > 15) return;
    if(!started) begin();
    uint16_t bit = 1 << pin;
    uint16_t newDir = mode == OUTPUT ? dir & ~bit : dir | bit;
    uint16_t newPull = mode == INPUT_PULLUP ? pullUps | bit : pullUps & ~bit;
    if(newPull != pullUps){
        pullUps = newPull;
        write16(MCP_GPPU, pullUps);
    }
    if(newDir != dir){
        dir = newDir;
        write16(MCP_IODIR, dir);
    }
}

void MobaBus_MCP23017::digitalWrite(uint8_t pin, bool level){
    if(pin > 15) return;
    if(!started) begin();
    uint16_t bit = 1 << pin;
    uint16_t newLatch = level ? latch | bit : latch & ~bit;
    if(newLatch == latch) return;
    latch = newLatch;
    write16(MCP_OLAT, latch);
}

uint16_t MobaBus_MCP23017::readAll(){
    if(!started) begin();
    uint16_t v;
    if(read16(MCP_GPIO, v)){
        inputs = v;
        haveInputs = true;
    }
    readAt = millis();
    return inputs;
}

bool MobaBus_MCP23017::digitalRead(uint8_t pin){
    if(pin > 15) return false;
    return readAll() & (1 << pin);
}

void MobaBus_MCP23017::setChannel(uint8_t channel, uint16_t value, bool inverted){
    if(channel > 15) return;
    bool on = value >= 2048;
    digitalWrite(channel, on != inverted);
    //output on the first use, after its level is set
    if(dir & (1 << channel)) pinMode(channel, OUTPUT);
}

void MobaBus_MCP23017::beginInput(uint8_t pin, bool pullUp){
    pinMode(pin, pullUp ? INPUT_PULLUP : INPUT);
    haveInputs = false;
}

uint16_t MobaBus_MCP23017::readInputs(){
    if(!haveInputs || millis() - readAt >= MCP_READ_INTERVAL) readAll();
    return inputs;
}
