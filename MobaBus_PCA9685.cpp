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

MobaBus_PCA9685::MobaBus_PCA9685(uint8_t i2cAddress, uint16_t frequency)
    : driver(i2cAddress) {
    this->frequency = frequency;
}

void MobaBus_PCA9685::begin(){
    if(started) return;
    started = true;
    driver.begin();
    driver.setPWMFreq(frequency);
    //400 kHz: a channel update takes ~0.15 ms instead of ~0.5 ms
    Wire.setClock(400000);
}

void MobaBus_PCA9685::setChannel(uint8_t channel, uint16_t value, bool inverted){
    if(!started) begin();
    if(value > 4095) value = 4095;
    //setPin handles fully on/off and the inversion
    driver.setPin(channel, value, inverted);
}
