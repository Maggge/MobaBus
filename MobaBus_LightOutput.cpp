/**
  MobaBus Light Output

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

#include "MobaBus_LightOutput.h"
#include "MobaBus_BoardIO.h"

MobaBus_LightOutput::MobaBus_LightOutput(){
}

MobaBus_LightOutput::MobaBus_LightOutput(uint8_t pin, bool inverted){
    this->pin = pin;
    this->inverted = inverted;
}

MobaBus_LightOutput::MobaBus_LightOutput(MobaBus_LedDriver &driver, uint8_t channel, bool inverted){
    this->driver = &driver;
    this->channel = channel & 0x0F;
    this->inverted = inverted;
}

bool MobaBus_LightOutput::connected(){
    return driver != NULL || pin != 255;
}

bool MobaBus_LightOutput::isDimmable(){
    if(driver != NULL) return driver->dimmable();
    return pin != 255 && digitalPinHasPWM(pin);
}

void MobaBus_LightOutput::begin(){
    if(driver != NULL){
        driver->begin();
    }
    else if(pin != 255){
        pinMode(pin, OUTPUT);
    }
    current = -1;
    setLevel(0);
}

void MobaBus_LightOutput::set(bool on){
    setLevel(on ? 255 : 0);
}

uint8_t MobaBus_LightOutput::level(){
    return current < 0 ? 0 : current;
}

void MobaBus_LightOutput::setLevel(uint8_t level){
    if(level == current) return;
    current = level;
    if(driver != NULL && !driver->dimmable()){
        driver->setChannel(channel, level >= 128 ? 4095 : 0, inverted);
    }
    else if(driver != NULL){
        //gamma 2: 0..255 -> 0..4095
        uint16_t v = ((uint32_t)level * level * 4095UL) / 65025UL;
        driver->setChannel(channel, v, inverted);
    }
    else if(pin != 255){
        if(digitalPinHasPWM(pin)){
            uint8_t v = ((uint16_t)level * level) / 255;
            if(level > 0 && v == 0) v = 1;      //the lowest steps stay visible
            analogWrite(pin, inverted ? 255 - v : v);
        }
        else{
            digitalWrite(pin, (level >= 128) != inverted);
        }
    }
}

uint8_t MobaBus_scaleLevel(uint8_t level, uint8_t min, uint8_t max){
    //min > max is allowed, the range is then inverted
    return min + ((int16_t)max - min) * level / 255;
}

void MobaBus_seedRandom(){
    static bool seeded = false;
    if(seeded) return;
    seeded = true;
    uint32_t seed = micros();
#if MOBABUS_UNIVERSAL_BOARD
    //analogRead() would take IO 1.. of the board away from its function
    seed ^= MobaBus_chipId() ^ SysTick->VAL;
#else
    //the lowest bits of open or busy analog inputs are noise
    for(uint8_t i = 0; i < 8; i++){
        seed = (seed << 3) ^ analogRead(A0 + i) ^ micros();
    }
#endif
    randomSeed(seed);
}
