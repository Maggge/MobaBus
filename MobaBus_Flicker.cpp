/**
  MobaBus Light Effects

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

#include "MobaBus_Flicker.h"
#include "MobaBus_Log.h"

MobaBus_Flicker::MobaBus_Flicker(MobaBus_LightOutput out, MobaBus_FlickerMode mode){
    init(F("MobaBus_Flicker"), ACCESSORIE, 6, 1);
    this->out[0] = out;
    outCount = 1;
    this->mode = mode;
}

MobaBus_Flicker::MobaBus_Flicker(MobaBus_LightOutput out1, MobaBus_LightOutput out2, MobaBus_FlickerMode mode){
    init(F("MobaBus_Flicker"), ACCESSORIE, 6, 1);
    out[0] = out1;
    out[1] = out2;
    outCount = 2;
    this->mode = mode;
}

void MobaBus_Flicker::setBrightness(uint8_t max){
    brightness = max;
}

void MobaBus_Flicker::setBrightness(uint8_t min, uint8_t max){
    minLevel = min;
    brightness = max;
}

bool MobaBus_Flicker::begin(){
    MobaBus_seedRandom();
    for(uint8_t i = 0; i < outCount; i++){
        out[i].begin();
        if(!out[i].isDimmable()){
            MOBABUS_SERIAL.println(F("MobaBus_Flicker: output without PWM, it only lights steadily"));
        }
    }
    if(loadState() > 0){
        setOn(true);
    }
    return true;
}

void MobaBus_Flicker::setOn(bool on){
    this->on = on;
    for(uint8_t i = 0; i < outCount; i++){
        if(on){
            level[i] = 200;
            interval[i] = 0;
            //without PWM it only lights steadily, a low brightness must not switch it off
            if(out[i].isDimmable()) out[i].setLevel(MobaBus_scaleLevel(level[i], minLevel, brightness));
            else out[i].set(true);
        }
        else{
            out[i].set(false);
        }
    }
    saveState(on);
}

bool MobaBus_Flicker::isOn(){
    return on;
}

void MobaBus_Flicker::step(uint8_t i){
    int16_t target;
    if(mode == FLICKER_CANDLE){
        //mostly bright with small changes, now and then a draught
        if(random(40) == 0) target = random(90, 150);
        else target = 200 + random(-25, 26);
        interval[i] = random(30, 70);
    }
    else if(i == 0){
        target = random(60, 256);
        interval[i] = random(20, 50);
    }
    else{
        //the second LED of a fire (embers) is calmer
        target = random(40, 200);
        interval[i] = random(60, 140);
    }
    //halfway to the target, the flame does not jump
    level[i] = (level[i] + target) / 2;
    out[i].setLevel(MobaBus_scaleLevel(level[i], minLevel, brightness));
}

void MobaBus_Flicker::loop(){
    if(!on) return;
    uint32_t now = millis();
    for(uint8_t i = 0; i < outCount; i++){
        if(!out[i].isDimmable()) continue;
        if(now - lastStep[i] >= interval[i]){
            lastStep[i] = now;
            step(i);
        }
    }
}

void MobaBus_Flicker::report(){
    uint8_t data[] = {on};
    controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
}

void MobaBus_Flicker::addressed(){
    report();
}

void MobaBus_Flicker::processPkg(MobaBus_Packet *pkg){
    if(pkg->meta.cmd == MOBA_SET){
        if(pkg->len < 1) return;
        if((bool)pkg->data[0] != on) setOn(pkg->data[0]);
        report();
    }
    else if(pkg->meta.cmd == GET){
        report();
    }
}

bool MobaBus_Flicker::getCV(uint8_t index, uint8_t &value){
    if(index == 0){ value = brightness; return true; }
    if(index == 1){ value = mode; return true; }
    if(index == 2){ value = minLevel; return true; }
    return false;
}

bool MobaBus_Flicker::setCV(uint8_t index, uint8_t value){
    if(index == 0){ brightness = value; return true; }
    if(index == 1){
        if(value > FLICKER_FIRE) return false;
        mode = value;
        return true;
    }
    if(index == 2){ minLevel = value; return true; }
    return false;
}
