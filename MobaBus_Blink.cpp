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

#include "MobaBus_Blink.h"

MobaBus_Blink::MobaBus_Blink(MobaBus_LightOutput out, uint16_t periodMs){
    init(F("MobaBus_Blink"), ACCESSORIE, 7, 1);
    this->out[0] = out;
    outCount = 1;
    period = periodMs < 20 ? 20 : periodMs;
}

MobaBus_Blink::MobaBus_Blink(MobaBus_LightOutput a, MobaBus_LightOutput b, uint16_t periodMs){
    init(F("MobaBus_Blink"), ACCESSORIE, 7, 1);
    out[0] = a;
    out[1] = b;
    outCount = 2;
    period = periodMs < 20 ? 20 : periodMs;
}

void MobaBus_Blink::setFade(uint16_t fadeMs){
    fade = fadeMs;
}

void MobaBus_Blink::setBrightness(uint8_t min, uint8_t max){
    minLevel = min;
    maxLevel = max;
}

bool MobaBus_Blink::begin(){
    for(uint8_t i = 0; i < outCount; i++){
        out[i].begin();
    }
    if(fade > period / 2) fade = period / 2;
    if(loadState() > 0){
        setOn(true);
    }
    return true;
}

void MobaBus_Blink::setOn(bool on){
    this->on = on;
    start = millis();
    lastUpdate = start - 10;
    if(!on){
        for(uint8_t i = 0; i < outCount; i++) out[i].set(false);
    }
    saveState(on);
}

bool MobaBus_Blink::isOn(){
    return on;
}

uint8_t MobaBus_Blink::levelAt(uint32_t phase){
    uint32_t half = period / 2;
    if(phase < half){
        if(fade && phase < fade) return (uint32_t)255 * phase / fade;
        return 255;
    }
    uint32_t t = phase - half;
    if(fade && t < fade) return 255 - (uint32_t)255 * t / fade;
    return 0;
}

void MobaBus_Blink::loop(){
    if(!on) return;
    uint32_t now = millis();
    //every 10 ms is smooth enough and keeps the I2C traffic of a PCA9685 low
    if(now - lastUpdate < 10) return;
    lastUpdate = now;
    uint32_t phase = (now - start) % period;
    for(uint8_t i = 0; i < outCount; i++){
        uint32_t p = (phase + (uint32_t)i * (period / 2)) % period;
        uint8_t l = levelAt(p);
        if(out[i].isDimmable()) out[i].setLevel(MobaBus_scaleLevel(l, minLevel, maxLevel));
        else out[i].set(l >= 128);
    }
}

void MobaBus_Blink::report(){
    uint8_t data[] = {on};
    controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
}

void MobaBus_Blink::addressed(){
    report();
}

void MobaBus_Blink::processPkg(MobaBus_Packet *pkg){
    if(pkg->meta.cmd == MOBA_SET){
        if(pkg->len < 1) return;
        if((bool)pkg->data[0] != on) setOn(pkg->data[0]);
        report();
    }
    else if(pkg->meta.cmd == GET){
        report();
    }
}

bool MobaBus_Blink::getCV(uint8_t index, uint8_t &value){
    uint16_t v;
    if(index == 0) v = period / 10;
    else if(index == 1) v = fade / 10;
    else if(index == 2) v = maxLevel;
    else if(index == 3) v = minLevel;
    else return false;
    value = v > 255 ? 255 : v;
    return true;
}

bool MobaBus_Blink::setCV(uint8_t index, uint8_t value){
    if(index == 0){
        if(value < 2) return false;
        period = (uint16_t)value * 10;
        if(fade > period / 2) fade = period / 2;
        return true;
    }
    if(index == 1){
        if((uint16_t)value * 10 > period / 2) return false;
        fade = (uint16_t)value * 10;
        return true;
    }
    if(index == 2){ maxLevel = value; return true; }
    if(index == 3){ minLevel = value; return true; }
    return false;
}
