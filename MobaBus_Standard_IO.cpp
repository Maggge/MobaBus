/**
  MobaBus Standard Inputs/Outputs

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

#include "MobaBus_Standard_IO.h"

MobaBus_Sensor::MobaBus_Sensor(uint8_t pin1, uint8_t pin2, uint8_t pin3, uint8_t pin4, uint8_t pin5, uint8_t pin6, uint8_t pin7, uint8_t pin8, bool pullup) {
    init(F("MobaBus_Sensor"), FEEDBACK, 100, 1);
    pullUp = pullup;
    pin[0] = pin1;
    pin[1] = pin2;
    pin[2] = pin3;
    pin[3] = pin4;
    pin[4] = pin5;
    pin[5] = pin6;
    pin[6] = pin7;
    pin[7] = pin8;
    //MOBABUS_NO_PIN or 0: input not used
    for(uint8_t i = 0; i < 8; i++){
        if(pin[i] == MOBABUS_NO_PIN) pin[i] = 0;
    }
}

MobaBus_Sensor::MobaBus_Sensor(MobaBus_InputDriver &driver, uint8_t pin1, uint8_t pin2, uint8_t pin3, uint8_t pin4, uint8_t pin5, uint8_t pin6, uint8_t pin7, uint8_t pin8, bool pullup) {
    init(F("MobaBus_Sensor"), FEEDBACK, 100, 1);
    inputs = &driver;
    pullUp = pullup;
    pin[0] = pin1;
    pin[1] = pin2;
    pin[2] = pin3;
    pin[3] = pin4;
    pin[4] = pin5;
    pin[5] = pin6;
    pin[6] = pin7;
    pin[7] = pin8;
}

//on a chip 0 is a pin, MOBABUS_NO_PIN marks an unused input
bool MobaBus_Sensor::used(uint8_t i){
    return inputs != NULL ? pin[i] < 16 : pin[i] != 0;
}

void MobaBus_Sensor::setInverted(uint8_t mask){
    invertMask = mask;
}

bool MobaBus_Sensor::readPin(uint8_t i){
    //with pull-up the input is active when it is pulled to GND
    bool level;
    if(inputs != NULL) level = (inputs->readInputs() >> pin[i]) & 1;
    else
#if defined(__AVR_ATmega328P__)
    //A6/A7 of the Nano are analog inputs only, no digitalRead() and no pull-up
    if(pin[i] == A6 || pin[i] == A7) level = analogRead(pin[i]) >= 512;
    else
#endif
    level = digitalRead(pin[i]);
    bool active = level ? !pullUp : pullUp;
    return active != (bool)(invertMask & (1 << i));
}

bool MobaBus_Sensor::begin(){
    for (int i = 0; i < 8; i++){
        if(!used(i)) continue;
        if(inputs != NULL) inputs->beginInput(pin[i], pullUp);
        else pinMode(pin[i], pullUp ? INPUT_PULLUP : INPUT);
    }
    //the real state, the first report must not claim "all free"
    for (int i = 0; i < 8; i++){
        if(used(i)) state[i] = readPin(i);
    }
    return true;
}

void MobaBus_Sensor::loop(){
    uint32_t now = millis();
    bool changed = false;
    for(int i = 0; i < 8; i++){
        if(!used(i)) continue;
        if(now - lastChange[i] < 80) continue;     //debounce, overflow safe
        bool newState = readPin(i);
        if(newState != state[i]){
            lastChange[i] = now;
            state[i] = newState;
            changed = true;
        }
    }
    if(changed){
        sendStates();
    }
}

void MobaBus_Sensor::addressed(){
    //the command station learns the state right after the start
    sendStates();
}

void MobaBus_Sensor::sendStates(){
    uint8_t states = 0;
    for (int i = 0; i < 8; i++){
        states = states | (state[i] << i);
    }
    uint8_t data[] = {states};
    controller->sendPkg(FEEDBACK, address(), INFO, 1, data);
}

void MobaBus_Sensor::processPkg(MobaBus_Packet *pkg){
    if(!initialized()) return;
    if(pkg->meta.type == getModuleType() && pkg->meta.address == address() && pkg->meta.cmd == GET){
        sendStates();
    }
}

bool MobaBus_Sensor::getCV(uint8_t index, uint8_t &value){
    if(index != 0) return false;
    value = invertMask;
    return true;
}

bool MobaBus_Sensor::setCV(uint8_t index, uint8_t value){
    if(index != 0) return false;
    //loop() reports the inputs that change with it
    invertMask = value;
    return true;
}

//----------------------   MobaBus_Output   -------------------------------------

MobaBus_Output::MobaBus_Output(uint8_t pin, bool inverted)
    : MobaBus_Output(MobaBus_LightOutput(pin), inverted) {
}

MobaBus_Output::MobaBus_Output(MobaBus_LightOutput out, bool inverted) {
    init(F("MobaBus_Output"), ACCESSORIE, 1, 1);
    this->out = out;
    this->inverted = inverted;
}

void MobaBus_Output::end(){
    out.set(false);
}

bool MobaBus_Output::begin(){
    out.begin();
    int32_t saved = loadState();
    state = saved > 0;
    started = true;
    write();
    return true;
}

void MobaBus_Output::write(){
    out.set(inverted ? !state : state);
}

void MobaBus_Output::loop() {
    return;
}

void MobaBus_Output::addressed(){
    uint8_t data[] = {state};
    controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
}

void MobaBus_Output::processPkg(MobaBus_Packet *pkg){
    if(pkg->meta.cmd == MOBA_SET){
        if(pkg->len < 1) return;
        setTurnout((bool)pkg->data[0]);
    }
    else if(pkg->meta.cmd == GET){
        uint8_t data[] = {state};
        controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
    }
}

void MobaBus_Output::setTurnout(bool dir){
    state = dir;
    write();
    saveState(dir);
    uint8_t data[] = {dir};
    controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
}

bool MobaBus_Output::getCV(uint8_t index, uint8_t &value){
    if(index != 0) return false;
    value = inverted;
    return true;
}

bool MobaBus_Output::setCV(uint8_t index, uint8_t value){
    if(index != 0 || value > 1) return false;
    inverted = value;
    //the CVs are applied before begin(), the pin is set up there
    if(started) write();
    return true;
}

//----------------------   MobaBus_Turnout_2pin   --------------------------------

MobaBus_Output_2pin::MobaBus_Output_2pin(uint8_t pin1, uint8_t pin2, bool inverted, uint16_t autoPowerOff){
    init(F("MobaBus_Output_2pin"), ACCESSORIE, 2, 1);
    pin[0] = pin1;
    pin[1] = pin2;
    this->inverted = inverted;
    this->autoPowerOff = autoPowerOff;
}

bool MobaBus_Output_2pin::begin(){
    pinMode(this->pin[0], OUTPUT);
    pinMode(this->pin[1], OUTPUT);
    digitalWrite(this->pin[0], inverted);
    digitalWrite(this->pin[1], inverted);
    started = true;
    //the position is only reported, switching the coils at every start is not wanted
    int32_t saved = loadState();
    state = saved > 0;
    return true;
}

void MobaBus_Output_2pin::loop(){
    if(autoPowerOff && active && millis() - powerOnAt >= autoPowerOff){
        setTurnout(state, false);
    }
}

void MobaBus_Output_2pin::addressed(){
    uint8_t data[] = {state};
    controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
}

void MobaBus_Output_2pin::processPkg(MobaBus_Packet *pkg){
    if(!initialized()) return;
    if(pkg->meta.type == getModuleType() && pkg->meta.address == address()){
        if(pkg->meta.cmd == MOBA_SET){
            if(pkg->len < 2) return;
            setTurnout((bool)pkg->data[0], (bool)pkg->data[1]);
        }
        else if(pkg->meta.cmd == GET){
            uint8_t data[] = {state};
            controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
        }
    }
}

void MobaBus_Output_2pin::setTurnout(bool dir, bool power){
    if(power){
        bool p = dir ? inverted : !inverted;
        digitalWrite(pin[0], p);
        digitalWrite(pin[1], !p);
        state = dir;
        active = true;
        powerOnAt = millis();
        saveState(dir);
        uint8_t data[] = {dir};
        controller->sendPkg(ACCESSORIE, address(), INFO, 1, data);
    }
    else{
        digitalWrite(pin[0], inverted);
        digitalWrite(pin[1], inverted);
        active = false;
    }
}

bool MobaBus_Output_2pin::getCV(uint8_t index, uint8_t &value){
    if(index == 0){
        value = autoPowerOff / 10 > 255 ? 255 : autoPowerOff / 10;
        return true;
    }
    if(index == 1){ value = inverted; return true; }
    return false;
}

bool MobaBus_Output_2pin::setCV(uint8_t index, uint8_t value){
    if(index == 0){
        autoPowerOff = (uint16_t)value * 10;
        return true;
    }
    if(index == 1){
        if(value > 1) return false;
        inverted = value;
        //both coils off with the new level, a running pulse is cut short
        if(started) setTurnout(state, false);
        return true;
    }
    return false;
}
