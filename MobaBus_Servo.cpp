/**
  MobaBus Servo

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

#include "MobaBus_Servo.h"

MobaBus_Servo::MobaBus_Servo(uint8_t pin, uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff) {
    init("MobaBus_Servo", ACCESSORIE, 3, 1);
    this->pin = pin;
    this->autoPowerOff = autoPowerOff;
    angles[0] = angle0;
    angles[1] = angle1;
    moveSpeed = (uint8_t)255 - speed;
}

bool MobaBus_Servo::begin(){
    //start where the turnout was (targetAngle was 0 before: the servo ran to 0 degrees
    //at every start), without a saved position at angle0
    int32_t saved = loadState();
    dir = saved > 0;
    actualAngle = targetAngle = angles[dir];
    servo.attach(pin);
    servo.write(actualAngle);
    active = true;
    //loop() switches the signal off after autoPowerOff, begin() does not wait
    idleSince = millis();
    return true;    
}

void MobaBus_Servo::loop(){
    uint32_t actualTime = millis();
    if(actualTime - lastMove < moveSpeed) return;
    lastMove = actualTime;
    if(actualAngle != targetAngle){
        if(!active){
            servo.attach(pin);
            active = true;
        }
        actualAngle += targetAngle > actualAngle ? 1 : -1;
        servo.write(actualAngle);
        idleSince = actualTime;
    }
    else if(autoPowerOff && active && actualTime - idleSince >= autoPowerOff){    
        active = false;
        servo.detach();
    }
}

void MobaBus_Servo::addressed(){
    uint8_t data[] = {dir};
    controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
}

void MobaBus_Servo::setAngles(uint8_t angle0, uint8_t angle1){
    angles[0] = angle0;
    angles[1] = angle1;
}

void MobaBus_Servo::setSpeed(uint8_t speed){
    moveSpeed = 255 - speed;
}

void MobaBus_Servo::setAutoPowerOff(uint16_t ms){
    autoPowerOff = ms;
}

void MobaBus_Servo::processPkg(MobaBus_Packet *pkg){
    if(pkg->meta.cmd == SET){
        if(pkg->len < 2) return;
        setTurnout((bool)pkg->data[0], (bool)pkg->data[1]);
    }
    else if(pkg->meta.cmd == GET){
        uint8_t data[] = {dir};
        controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
    }
}

void MobaBus_Servo::setTurnout(bool dir, bool power){
    if(power){
        this->dir = dir;
        targetAngle = angles[dir];
        saveState(dir);
        uint8_t data[] = {dir};
        controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
    }
    else if(actualAngle == targetAngle){
        //the deactivate command only switches the signal off when the servo has arrived,
        //it comes right after the activate command and must not stop the move
        if(autoPowerOff){
            servo.detach();
            active = false;
        }
    }
}

bool MobaBus_Servo::getCV(uint8_t index, uint8_t &value){
    switch(index){
        case 0: value = angles[0]; return true;
        case 1: value = angles[1]; return true;
        case 2: value = 255 - moveSpeed; return true;
        case 3: value = autoPowerOff / 10 > 255 ? 255 : autoPowerOff / 10; return true;
    }
    return false;
}

bool MobaBus_Servo::setCV(uint8_t index, uint8_t value){
    switch(index){
        case 0:
        case 1:
            if(value > 180) return false;
            angles[index] = value;
            //the servo moves to the new angle at once when it is in this position,
            //so the turnout can be adjusted while watching it
            if(dir == index) targetAngle = value;
            return true;
        case 2: setSpeed(value); return true;
        case 3: autoPowerOff = (uint16_t)value * 10; return true;
    }
    return false;
}
