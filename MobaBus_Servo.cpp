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
#include <new>

#ifndef MAX_SERVOS
#define MAX_SERVOS 12
#endif

/*
  Servo objects of the library, made when they are first needed and then reused. The constructor
  of Servo takes a channel of the library for good: built in the module, every new configuration
  of a universal board took another one, the old ones still used time in every 20 ms frame and after
  12 configurations no servo got a channel any more.
*/
alignas(Servo) static uint8_t servoStore[MAX_SERVOS][sizeof(Servo)];
static uint8_t servoMade = 0;
static uint16_t servoBusy = 0;

static Servo *servoAcquire(){
    for(uint8_t i = 0; i < servoMade; i++){
        if(!(servoBusy & (1 << i))){
            servoBusy |= 1 << i;
            return (Servo *)servoStore[i];
        }
    }
    if(servoMade >= MAX_SERVOS || servoMade >= 16) return NULL;
    Servo *s = new(servoStore[servoMade]) Servo();
    servoBusy |= 1 << servoMade;
    servoMade++;
    return s;
}

static void servoRelease(Servo *s){
    for(uint8_t i = 0; i < servoMade; i++){
        if((Servo *)servoStore[i] == s) servoBusy &= ~(1 << i);
    }
}

MobaBus_Servo::MobaBus_Servo(uint8_t pin, uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff) {
    init(F("MobaBus_Servo"), ACCESSORIE, 3, 1);
    this->pin = pin;
    this->autoPowerOff = autoPowerOff;
    angles[0] = angle0;
    angles[1] = angle1;
    moveSpeed = (uint8_t)255 - speed;
}

MobaBus_Servo::MobaBus_Servo(MobaBus_LedDriver &driver, uint8_t channel, uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff)
    : MobaBus_Servo(channel, angle0, angle1, speed, autoPowerOff) {
    this->driver = &driver;
}

void MobaBus_Servo::attachSignal(){
    if(driver != NULL) return;
    if(servo == NULL) servo = servoAcquire();
    if(servo == NULL) return;
    servo->attach(pin);
#if defined(ARDUINO_ARCH_STM32) && defined(TIMER_SERVO)
    //the pulses are switched in the interrupt of the servo timer (lowest priority by default):
    //USB or I2C interrupts in between made them longer, the servo twitched
    NVIC_SetPriority(getTimerUpIrq(TIMER_SERVO), 0);
#endif
}

void MobaBus_Servo::writeSignal(uint8_t angle){
    //the pulse of the Servo library: 544 us at 0 degrees, 2400 us at 180 degrees
    if(driver != NULL) driver->setPulseUs(pin, 544 + (uint16_t)angle * 1856 / 180);
    else if(servo != NULL) servo->write(angle);
}

void MobaBus_Servo::detachSignal(){
    if(driver != NULL){
        driver->setPulseUs(pin, 0);
        return;
    }
    if(servo == NULL) return;
#if !defined(__AVR_ATmega328P__)
    //only between two pulses: detached during a pulse the pin stayed HIGH (the timer interrupt
    //no longer ends the pulse), the servo saw a never ending pulse. Not on the Nano: no flash left
    for(uint16_t i = 0; i < 20000; i++){
        noInterrupts();
        bool low = digitalRead(pin) == LOW;
        if(low) servo->detach();
        interrupts();
        if(low) break;
    }
    servo->detach();
    digitalWrite(pin, LOW);
#else
    servo->detach();
#endif
}

void MobaBus_Servo::end(){
    if(active) detachSignal();
    active = false;
    if(servo != NULL){
        servoRelease(servo);
        servo = NULL;
    }
}

bool MobaBus_Servo::begin(){
    //start where the turnout was (targetAngle was 0 before: the servo ran to 0 degrees
    //at every start), without a saved position at angle0
    int32_t saved = loadState();
    dir = saved > 0;
    actualAngle = targetAngle = angles[dir];
    attachSignal();
    writeSignal(actualAngle);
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
            attachSignal();
            active = true;
        }
        actualAngle += targetAngle > actualAngle ? 1 : -1;
        writeSignal(actualAngle);
        idleSince = actualTime;
    }
    else if(autoPowerOff && active && actualTime - idleSince >= autoPowerOff){    
        active = false;
        detachSignal();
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
    if(pkg->meta.cmd == MOBA_SET){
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
            detachSignal();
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
