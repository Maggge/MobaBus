/**
  MobaBus PCA9685 LED driver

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

#include "MobaBus_PCA9685.h"

#define PCA_MODE1       0x00
#define PCA_MODE2       0x01
#define PCA_LED0        0x06
#define PCA_ALL_LED     0xFA
#define PCA_PRESCALE    0xFE
#define PCA_SLEEP       0x10
#define PCA_AUTO_INC    0x20
#define PCA_RESTART     0x80
#define PCA_OUTDRV      0x04    //totem pole outputs
#define PCA_FULL        0x1000  //bit 12 of ON/OFF: channel fully on/off
#define PCA_CLOCK       25000000UL

MobaBus_PCA9685::MobaBus_PCA9685(uint8_t i2cAddress, uint16_t frequency){
    this->i2cAddress = i2cAddress;
    setFrequency(frequency);
}

void MobaBus_PCA9685::setFrequency(uint16_t frequency){
    if(frequency < 24) frequency = 24;
    if(frequency > 1526) frequency = 1526;
    this->frequency = frequency;
    //prescale = round(clock / (4096 * f)) - 1
    uint32_t div = 4096UL * frequency;
    prescale = (PCA_CLOCK + div / 2) / div - 1;
    started = false;
}

uint16_t MobaBus_PCA9685::getFrequency(){
    return frequency;
}

void MobaBus_PCA9685::writeReg(uint8_t reg, uint8_t value){
    Wire.beginTransmission(i2cAddress);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission();
}

void MobaBus_PCA9685::writeChannel(uint8_t channel, uint16_t on, uint16_t off){
    Wire.beginTransmission(i2cAddress);
    Wire.write(channel == 255 ? PCA_ALL_LED : PCA_LED0 + 4 * channel);
    Wire.write(on & 0xFF);
    Wire.write(on >> 8);
    Wire.write(off & 0xFF);
    Wire.write(off >> 8);
    Wire.endTransmission();
}

bool MobaBus_PCA9685::present(){
    Wire.begin();
#ifdef WIRE_HAS_TIMEOUT
    //no board and no pull-ups: the bus must not hang
    Wire.setWireTimeout(25000, true);
#endif
    Wire.beginTransmission(i2cAddress);
    return Wire.endTransmission() == 0;
}

void MobaBus_PCA9685::begin(){
    if(started) return;
    started = true;
    Wire.begin();
    //400 kHz: a channel update takes ~0.15 ms instead of ~0.5 ms
    Wire.setClock(400000);
    //the prescaler can only be written while the oscillator sleeps
    writeReg(PCA_MODE1, PCA_SLEEP);
    writeReg(PCA_PRESCALE, prescale);
    writeReg(PCA_MODE2, PCA_OUTDRV);
    writeReg(PCA_MODE1, PCA_AUTO_INC);
    delayMicroseconds(500);             //oscillator start
    writeReg(PCA_MODE1, PCA_AUTO_INC | PCA_RESTART);
}

void MobaBus_PCA9685::setChannel(uint8_t channel, uint16_t value, bool inverted){
    if(!started) begin();
    if(value > 4095) value = 4095;
    if(inverted) value = 4095 - value;
    if(value == 4095) writeChannel(channel & 0x0F, PCA_FULL, 0);
    else if(value == 0) writeChannel(channel & 0x0F, 0, PCA_FULL);
    else writeChannel(channel & 0x0F, 0, value);
}

void MobaBus_PCA9685::setPulseUs(uint8_t channel, uint16_t us){
    if(!started) begin();
    if(us == 0){
        writeChannel(channel & 0x0F, 0, PCA_FULL);
        return;
    }
    //one step is (prescale + 1) / 25 MHz
    uint32_t ticks = (uint32_t)us * 25 / (prescale + 1);
    if(ticks > 4095) ticks = 4095;
    writeChannel(channel & 0x0F, 0, ticks);
}

void MobaBus_PCA9685::allOff(){
    if(!started) begin();
    writeChannel(255, 0, PCA_FULL);
}
