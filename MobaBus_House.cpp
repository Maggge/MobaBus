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

#include "MobaBus_House.h"

MobaBus_House::MobaBus_House(MobaBus_LightOutput permanent){
    init(F("MobaBus_House"), ACCESSORIE, 5, 1);
    main = permanent;
}

bool MobaBus_House::addRoom(MobaBus_LightOutput out, MobaBus_RoomType type){
    if(roomCount >= HOUSE_MAX_ROOMS) return false;
    Room &r = rooms[roomCount++];
    r.out = out;
    r.type = type;
    r.lit = false;
    r.next = 0;
    r.tvNext = 0;
    return true;
}

void MobaBus_House::setRoomTimes(uint16_t onMinSec, uint16_t onMaxSec, uint16_t offMinSec, uint16_t offMaxSec){
    onMin = onMinSec;
    onMax = onMaxSec < onMinSec ? onMinSec : onMaxSec;
    offMin = offMinSec;
    offMax = offMaxSec < offMinSec ? offMinSec : offMaxSec;
}

void MobaBus_House::setSwitchTimes(uint16_t startupSec, uint16_t shutdownSec){
    startup = startupSec;
    shutdown = shutdownSec;
}

void MobaBus_House::setBrightness(uint8_t min, uint8_t max){
    minLevel = min;
    maxLevel = max;
}

void MobaBus_House::light(MobaBus_LightOutput &out){
    //without PWM a low brightness must not switch the light off
    if(out.isDimmable()) out.setLevel(maxLevel);
    else out.set(true);
}

bool MobaBus_House::due(uint32_t now, uint32_t at){
    return (int32_t)(now - at) >= 0;    //overflow safe for times up to 24 days
}

uint32_t MobaBus_House::randomMs(uint16_t minSec, uint16_t maxSec){
    return (uint32_t)random((long)minSec * 1000L, (long)maxSec * 1000L + 1);
}

bool MobaBus_House::begin(){
    MobaBus_seedRandom();
    main.begin();
    for(uint8_t i = 0; i < roomCount; i++){
        rooms[i].out.begin();
    }
    //on after a restart if it was on before
    if(loadState() > 0){
        setOn(true);
    }
    return true;
}

void MobaBus_House::setOn(bool on){
    uint32_t now = millis();
    switchedAt = now;
    if(on){
        this->on = true;
        stopping = false;
        light(main);
        for(uint8_t i = 0; i < roomCount; i++){
            Room &r = rooms[i];
            //dark rooms come on one after another, lit ones keep their time
            if(!r.lit) r.next = now + randomMs(0, startup);
        }
    }
    else{
        this->on = false;
        stopping = true;
        for(uint8_t i = 0; i < roomCount; i++){
            Room &r = rooms[i];
            if(r.lit) r.next = now + randomMs(0, shutdown);
        }
    }
    saveState(on);
}

bool MobaBus_House::isOn(){
    return on;
}

void MobaBus_House::loop(){
    uint32_t now = millis();
    //rooms switch in seconds and the TV changes at most every 30 ms,
    //checking every 20 ms is enough and keeps the loop of a command station fast
    if(now - lastCheck < 20) return;
    lastCheck = now;
    bool anyLit = false;
    for(uint8_t i = 0; i < roomCount; i++){
        Room &r = rooms[i];
        if(r.lit){
            if(due(now, r.next)){
                r.lit = false;
                r.out.set(false);
                //stays dark when the house is switched off
                r.next = now + randomMs(offMin, offMax);
            }
            else if(r.type == ROOM_TV && r.out.isDimmable() && (int16_t)((uint16_t)now - r.tvNext) >= 0){
                //a TV changes its brightness with every scene, sometimes a fast flicker
                r.out.setLevel(MobaBus_scaleLevel(random(256), minLevel, maxLevel));
                r.tvNext = (uint16_t)now + (random(10) == 0 ? random(30, 80) : random(150, 900));
            }
        }
        else if(on && due(now, r.next)){
            r.lit = true;
            light(r.out);
            r.tvNext = (uint16_t)now;
            r.next = now + randomMs(onMin, onMax);
        }
        anyLit |= r.lit;
    }
    if(stopping && !anyLit && due(now, switchedAt + (uint32_t)shutdown * 1000UL)){
        //the permanent light goes last
        stopping = false;
        main.set(false);
    }
}

void MobaBus_House::report(){
    uint8_t data[] = {on};
    controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
}

void MobaBus_House::addressed(){
    report();
}

void MobaBus_House::processPkg(MobaBus_Packet *pkg){
    if(pkg->meta.cmd == MOBA_SET){
        if(pkg->len < 1) return;
        //the deactivate command of a turnout (power 0) carries the same direction
        if((bool)pkg->data[0] != on) setOn(pkg->data[0]);
        report();
    }
    else if(pkg->meta.cmd == GET){
        report();
    }
}

bool MobaBus_House::getCV(uint8_t index, uint8_t &value){
    uint16_t sec;
    switch(index){
        case 0: sec = onMin; break;
        case 1: sec = onMax; break;
        case 2: sec = offMin; break;
        case 3: sec = offMax; break;
        case 4: sec = startup; break;
        case 5: sec = shutdown; break;
        case 6: value = maxLevel; return true;
        case 7: value = minLevel; return true;
        default: return false;
    }
    sec = (sec + 5) / 10;
    value = sec > 255 ? 255 : sec;
    return true;
}

bool MobaBus_House::setCV(uint8_t index, uint8_t value){
    uint16_t sec = (uint16_t)value * 10;
    switch(index){
        case 0: onMin = sec; if(onMax < onMin) onMax = onMin; return true;
        case 1: if(sec < onMin) return false; onMax = sec; return true;
        case 2: offMin = sec; if(offMax < offMin) offMax = offMin; return true;
        case 3: if(sec < offMin) return false; offMax = sec; return true;
        case 4: startup = sec; return true;
        case 5: shutdown = sec; return true;
        case 6:
            maxLevel = value;
            //the lights that are on take the new brightness at once
            if(on || stopping) light(main);
            for(uint8_t i = 0; i < roomCount; i++){
                if(rooms[i].lit && rooms[i].type != ROOM_TV) light(rooms[i].out);
            }
            return true;
        case 7: minLevel = value; return true;
    }
    return false;
}
