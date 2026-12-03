/**
  MobaBus dimmable light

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

#include "MobaBus_Light.h"

MobaBus_Light::MobaBus_Light(MobaBus_LightOutput out){
    init(F("MobaBus_Light"), ACCESSORIE, 8, 1);
    this->out = out;
}

void MobaBus_Light::setBrightness(uint8_t min, uint8_t max){
    minLevel = min;
    maxLevel = max;
}

void MobaBus_Light::setFade(uint16_t fadeMs){
    fade = fadeMs;
}

bool MobaBus_Light::begin(){
    out.begin();
    on = loadState() > 0;
    pos = on ? 255 : 0;
    apply();
    return true;
}

void MobaBus_Light::end(){
    out.set(false);
}

void MobaBus_Light::apply(){
    if(out.isDimmable()) out.setLevel(MobaBus_scaleLevel(pos, minLevel, maxLevel));
    else out.set(pos >= 128);
}

void MobaBus_Light::loop(){
    uint8_t target = on ? 255 : 0;
    if(pos == target) return;
    uint32_t now = millis();
    uint32_t elapsed = now - lastStep;
    //steps of the fade that are due since the last one
    uint32_t steps = fade ? elapsed * 255 / fade : 255;
    if(steps == 0) return;
    lastStep = now;
    if(on) pos = steps >= (uint32_t)(255 - pos) ? 255 : pos + steps;
    else pos = steps >= pos ? 0 : pos - steps;
    apply();
}

void MobaBus_Light::setOn(bool on){
    if(on != this->on) lastStep = millis();
    this->on = on;
    if(fade == 0 || !out.isDimmable()){
        pos = on ? 255 : 0;
        apply();
    }
    saveState(on);
}

bool MobaBus_Light::isOn(){
    return on;
}

void MobaBus_Light::report(){
    uint8_t data[] = {on};
    controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
}

void MobaBus_Light::addressed(){
    report();
}

void MobaBus_Light::processPkg(MobaBus_Packet *pkg){
    if(pkg->meta.cmd == MOBA_SET){
        if(pkg->len < 1) return;
        if((bool)pkg->data[0] != on) setOn(pkg->data[0]);
        report();
    }
    else if(pkg->meta.cmd == GET){
        report();
    }
}

bool MobaBus_Light::getCV(uint8_t index, uint8_t &value){
    switch(index){
        case 0: value = maxLevel; return true;
        case 1: value = minLevel; return true;
        case 2: value = fade / 10 > 255 ? 255 : fade / 10; return true;
    }
    return false;
}

bool MobaBus_Light::setCV(uint8_t index, uint8_t value){
    switch(index){
        case 0: maxLevel = value; break;
        case 1: minLevel = value; break;
        case 2: fade = (uint16_t)value * 10; return true;
        default: return false;
    }
    //a new brightness is seen at once (CVs come before begin(), the output is set up there)
    if(controller != NULL && initialized()) apply();
    return true;
}
