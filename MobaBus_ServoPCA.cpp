/**
  MobaBus Servo PCA9685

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

#include "MobaBus_ServoPCA.h"

//delegate in the initializer list, a constructor call in the body only built a temporary
//object and left this one uninitialized
MobaBus_ServoPCA::MobaBus_ServoPCA(uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff)
    : MobaBus_ServoPCA((uint16_t)0x40, angle0, angle1, speed, autoPowerOff) {
}

MobaBus_ServoPCA::MobaBus_ServoPCA(uint16_t addr, uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff)
    : servoBoard(addr) {
    init(F("MobaBus_ServoPCA"), ACCESSORIE, 4, PCA_SERVOS);
    this->autoPowerOff = autoPowerOff;
    for(uint8_t i = 0; i < PCA_SERVOS; i++){
        angles[i][0] = angle0;
        angles[i][1] = angle1;
        active[i] = false;
        remainingTime[i] = 0;
    }
    moveSpeed = (uint8_t)255 - speed;
}

bool MobaBus_ServoPCA::begin(){
    servoBoard.begin();
    servoBoard.setPWMFreq(60);

    //saved positions, without them all servos start at angle0
    int32_t saved = loadState();
    positions = saved < 0 ? 0 : (uint16_t)saved;
    for(uint8_t i = 0; i < PCA_SERVOS; i++){
        uint8_t a = angles[i][(positions >> i) & 1];
        actualAngle[i] = targetAngle[i] = a;
    }
    //loop() switches the servos on one by one, all at once would draw a lot of current
    startChannel = 0;
    lastStart = millis();
    return true;
}

void MobaBus_ServoPCA::writeAngle(uint8_t ch, uint8_t angle){
    servoBoard.setPWM(ch, 0, map(angle, 0, 180, SERVOMIN, SERVOMAX));
}

void MobaBus_ServoPCA::loop(){
    uint32_t actualTime = millis();
    if(startChannel < PCA_SERVOS){
        if(actualTime - lastStart >= 20){
            lastStart = actualTime;
            writeAngle(startChannel, actualAngle[startChannel]);
            active[startChannel] = true;
            remainingTime[startChannel] = autoPowerOff;
            startChannel++;
        }
        return;
    }
    if(actualTime - lastMove < moveSpeed) return;
    uint16_t elapsed = actualTime - lastMove;
    lastMove = actualTime;
    for(int i = 0; i < PCA_SERVOS; i++){
        if(actualAngle[i] != targetAngle[i]){
            actualAngle[i] += targetAngle[i] > actualAngle[i] ? 1 : -1;
            writeAngle(i, actualAngle[i]);
            active[i] = true;
            remainingTime[i] = autoPowerOff;
        }
        else if(active[i] && autoPowerOff){
            remainingTime[i] -= elapsed;
            if(remainingTime[i] <= 0){
                active[i] = false;
                servoBoard.setPWM(i, 0, 4096);      //signal off
            }
        }
    }
}

void MobaBus_ServoPCA::addressed(){
    for(uint8_t i = 0; i < PCA_SERVOS; i++){
        uint8_t data[] = {(uint8_t)((positions >> i) & 1)};
        controller->sendPkg(ACCESSORIE, address() + i, INFO, 1, data);
    }
}

void MobaBus_ServoPCA::setAngles(uint8_t channel, uint8_t angle0, uint8_t angle1){
    if(channel >= PCA_SERVOS) return;
    angles[channel][0] = angle0;
    angles[channel][1] = angle1;
}

void MobaBus_ServoPCA::processPkg(MobaBus_Packet *pkg){
    uint8_t ch = pkg->meta.address - address();
    if(ch >= PCA_SERVOS) return;
    if(pkg->meta.cmd == MOBA_SET){
        if(pkg->len < 2) return;
        setTurnout(ch, pkg->data[0], pkg->data[1]);
    }
    else if(pkg->meta.cmd == GET){
        uint8_t data[] = {(uint8_t)((positions >> ch) & 1)};
        controller->sendPkg(ACCESSORIE, pkg->meta.address, INFO, 1, data);
    }
}

void MobaBus_ServoPCA::setTurnout(uint8_t pin, uint8_t dir, bool power){
    if(pin >= PCA_SERVOS) return;
    if(power){
        dir = dir ? 1 : 0;
        targetAngle[pin] = angles[pin][dir];
        if(dir) positions |= (1 << pin);
        else positions &= ~(1 << pin);
        saveState(positions);
        uint8_t data[] = {dir};
        controller->sendPkg(ACCESSORIE, address() + pin, INFO, 1, data);
    }
    else if(actualAngle[pin] == targetAngle[pin] && autoPowerOff){
        //like MobaBus_Servo: the deactivate command must not stop a running move
        servoBoard.setPWM(pin, 0, 4096);
        active[pin] = false;
    }
}

bool MobaBus_ServoPCA::getCV(uint8_t index, uint8_t &value){
    switch(index){
        case 0: value = angles[0][0]; return true;
        case 1: value = angles[0][1]; return true;
        case 2: value = 255 - moveSpeed; return true;
        case 3: value = autoPowerOff / 10 > 255 ? 255 : autoPowerOff / 10; return true;
    }
    return false;
}

bool MobaBus_ServoPCA::setCV(uint8_t index, uint8_t value){
    switch(index){
        case 0:
        case 1:
            if(value > 180) return false;
            for(uint8_t i = 0; i < PCA_SERVOS; i++){
                angles[i][index] = value;
                if(((positions >> i) & 1) == index) targetAngle[i] = value;
            }
            return true;
        case 2: moveSpeed = 255 - value; return true;
        case 3: autoPowerOff = (uint16_t)value * 10; return true;
    }
    return false;
}
