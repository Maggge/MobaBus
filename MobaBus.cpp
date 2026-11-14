/**
  MobaBus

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
**/


#include "MobaBus.h"

MobaBus::MobaBus(){
    useEEPROM = false;
}

    
MobaBus::MobaBus(uint16_t EEPROMstart, uint8_t progPin, uint8_t statusLed){
    useEEPROM = true;
    eepromStart = EEPROMstart;
    this->progPin = progPin;
    led = statusLed;
}

uint8_t MobaBus::attachInterface(MobaBus_Interface *interface){
    for(uint8_t i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] == interface){
            return i;
        }
    }

    for(uint8_t i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] == NULL){
            bus[i] = interface;
            interface->begin();
            return i;
        }
    }
    return 255;
}


bool MobaBus::dettachInterface(MobaBus_Interface *interface){
    for(uint8_t i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] == interface){
            bus[i] = NULL;
            return true;
        }
    }
    return false;
}

bool MobaBus::dettachInterface(uint8_t id){
    if(id >= MAX_BUS_INTERFACES) return false;
    bus[id] = NULL;
    return true;
}

uint8_t MobaBus::attachModule(MobaBus_Module *module){
    for(uint8_t i = 0; i < MAX_MODULES; i++){
        if(modules[i] == module){
            return i;
        }
    }

    for(uint8_t i = 0; i < MAX_MODULES; i++){
        if(modules[i] == NULL){
            if(attachModule(module, i)){
                return i;
            }
            else{
                return 254;
            }
        }
    }
    return 255;

}

bool MobaBus::attachModule(MobaBus_Module *module, uint8_t id){
    module->controller = this;
    module->moduleID = id; 
    Serial.print("Attach " + module->moduleName() + " with ID ");
    Serial.print(module->moduleID);
    Serial.print("...");
    if(module->begin()){
        modules[id] = module;
        
        Serial.println(" OK!");
        if(useEEPROM){
            Serial.print("Load config on EEPROM Addr ");
            Serial.print(getEEPROMAddress(id));
            Serial.print("....");
            Serial.println(module->loadConf(getEEPROMAddress(id)));
            if(module->address() == 0){
                //addressed in loop(), the other modules keep working meanwhile
                if(!addressModule(id)){
                    Serial.println(F("No address yet, addressed after the current module"));
                }
            }
        } 
    }
    else{
        Serial.println("Failed!");
        return false;
    }
    return true;
}
    
bool MobaBus::dettachModule(MobaBus_Module *module){
    for(uint8_t i = 0; i < MAX_MODULES; i++){
        if(modules[i] == module){
            //without EEPROM getEEPROMAddress() is -1, as uint16_t that wrote to the end of the EEPROM
            int16_t a = getEEPROMAddress(i);
            if(a >= 0){
                for(uint16_t e = a; e < (uint16_t)a + MODULE_MAX_CONFIG_SIZE; e++){
                    EEPROM.update(e, 0);
                }
            }
            modules[i] = NULL;
            return true;
        }
    }
    return false;
}

bool MobaBus::dettachModule(uint8_t id){
    if(id >= MAX_MODULES) return false;
    modules[id] = NULL;
    return true;
}


int16_t MobaBus::getEEPROMAddress(uint8_t moduleId){
    if(!useEEPROM || moduleId >= MAX_MODULES) return -1;
    return eepromStart + 1 + ((moduleId) * MODULE_MAX_CONFIG_SIZE);
}

uint8_t MobaBus::sendPkg(MobaBus_Packet *pkg){
    return sendPkg(pkg->meta.type, pkg->meta.address, pkg->meta.port, pkg->meta.cmd, pkg->len, pkg->data, pkg->busId);
}

uint8_t MobaBus::sendPkg(MobaDevType type, uint16_t addr, MobaCmd cmd, uint8_t len, uint8_t *data, char skip){
    return sendPkg(type, addr, 0, cmd, len, data, skip);
}

uint8_t MobaBus::sendPkg(MobaDevType type, uint16_t addr, uint8_t port, MobaCmd cmd, uint8_t len, uint8_t *data, char skip){
    if(addr > 0x3FFF || port > 0x7F) return 255;
    //number of interfaces the packet could not be sent on, 0 = ok
    //(err *= ... started with 0 and always returned 0)
    uint8_t err = 0;
    for (int i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] != NULL && i != skip){
            if(!bus[i]->Send(type, addr, port, cmd, len, data)) err++;
        }
    }
    return err;
}

void MobaBus::begin(bool routing, void (*firstboot)()){
    this->routing = routing;
    if(useEEPROM){
        pinMode(progPin, INPUT_PULLUP);
        pinMode(led, OUTPUT);
        //the LED shows the start for a second, loop() switches it off
        digitalWrite(led, HIGH);
        ledOnSince = millis();
        ledStartup = true;
        if(digitalRead(progPin) == LOW){
            Serial.print(F("MobaBus: programming pin "));
            Serial.print(progPin);
            Serial.println(F(" is LOW at start, ignored until it is released"));
        }
        if(EEPROM.read(eepromStart) != 21){
            if(firstboot != NULL){
                firstboot();
            }
            EEPROM.update(eepromStart, 21);
        }
        return;
    }
    if(firstboot != NULL){
        firstboot();
    }
}


void MobaBus::loop(){
    MobaBus_Packet pkg;
    loop(&pkg);
}

bool MobaBus::loop(MobaBus_Packet *pkg){
    uint32_t pressedFor = 0;
    if(useEEPROM){
        if(ledStartup && millis() - ledOnSince >= 1000){
            ledStartup = false;
            digitalWrite(led, LOW);
        }
        pressedFor = progButton();
        if(pressedFor >= 10000){
            reset();
        }
    }
    for(int i = 0; i < MAX_MODULES; i++){
        if(modules[i] != NULL && modules[i]->initialized()){
            modules[i]->loop();
        }
    }

    bool received = receive(pkg);
    if(addressingId >= 0){
        addressingLoop(pkg, received, pressedFor);
    }
    return received;
}

uint32_t MobaBus::progButton(){
    if(!useEEPROM) return 0;    //progPin is not configured without EEPROM
    if(!progArmed){
        //a pin that is LOW from the start is no pressed button
        if(digitalRead(progPin) == HIGH){
            progArmed = true;
            lastChange = millis();
        }
        return 0;
    }
    if(millis() - lastChange < 50){
        if(pressed){
            return millis() - lastChange;
        }
        else{
            return 0;
        }   
    }
    else if(pressed && digitalRead(progPin) == LOW){
        uint32_t t = millis() - lastChange;
        return t;
    }
    else if(!pressed && digitalRead(progPin) == LOW){
        lastChange = millis();
        pressed = true;
        Serial.println("Button pressed");
    }
    else if(pressed && digitalRead(progPin) == HIGH){
        pressed = false;
        lastChange = millis();
        Serial.println("Button released");
        return 0;
    }
    return 0;
}

bool MobaBus::receive(MobaBus_Packet *pkg){
    for(int i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] != NULL){
            if(bus[i]->Receive(*pkg)){
                pkg->busId = i;
                if(routing){
                    sendPkg(pkg);
                }
                processPkg(pkg);
                return true;
            }
        }
    }
    return false;
}

void MobaBus::processPkg(MobaBus_Packet *pkg){
    for(int i = 0; i < MAX_MODULES; i++){
        if(modules[i] != NULL){
            if(modules[i]->initialized() && pkg->meta.type == modules[i]->getModuleType() && pkg->meta.address >= modules[i]->address() && pkg->meta.address < modules[i]->address()+modules[i]->usedChannels()){
                modules[i]->processPkg(pkg);
            }
        }
    }
}

bool MobaBus::addressModule(uint8_t id){
    if(!useEEPROM || id >= MAX_MODULES || modules[id] == NULL) return false;
    if(addressingId == (int8_t)id) return true;
    if(addressingId >= 0) return false;     //startNextAddressing() picks it up later
    addressingId = id;
    progMode = false;
    ledStartup = false;     //the addressing blinks the LED now
    lastBlink = millis();
    Serial.print(F("Start Addressing of module "));
    Serial.println(id);
    return true;
}

bool MobaBus::addressing(){
    return addressingId >= 0;
}

void MobaBus::startNextAddressing(){
    for(uint8_t i = 0; i < MAX_MODULES; i++){
        if(modules[i] != NULL && !modules[i]->initialized()){
            addressModule(i);
            return;
        }
    }
}

void MobaBus::addressingLoop(MobaBus_Packet *pkg, bool received, uint32_t pressedFor){
    MobaBus_Module *module = modules[addressingId];
    if(module == NULL || module->initialized()){
        //detached or addressed in another way in the meantime
        addressingId = -1;
        startNextAddressing();
        return;
    }

    uint32_t now = millis();
    uint16_t interval;
    switch (module->getModuleType()){
        case FEEDBACK:      interval = 1000; break;
        case ACCESSORIE:    interval = 500; break;
        default:            interval = 2000; break;
    }
    if(progMode) interval = 200;
    if(now - lastBlink >= interval){
        ledState = !ledState;
        digitalWrite(led, ledState);
        lastBlink = now;
    }

    if(!progMode && pressedFor >= 5000){
        //holding on to 10s erases the storage, loop() takes care of that
        progMode = true;
        progStart = now;
        Serial.println(F("Wait for Address"));
    }
    if(progMode && now - progStart >= 30000){
        progMode = false;
        Serial.println(F("Exit progmode"));
    }

    if(progMode && received && pkg->meta.type == module->getModuleType() && pkg->meta.cmd == SET){
        if(module->programmAddress(pkg->meta.address) > 0){
            module->storeConf(getEEPROMAddress(addressingId));
            progMode = false;
            ledState = false;
            digitalWrite(led, LOW);
            addressingId = -1;
            startNextAddressing();
        }
    }
}

void MobaBus::reset(){
    Serial.println("Reset....");
    for(int i = 0; i < 10; i++){
        digitalWrite(led, HIGH);
        delay(200);
        digitalWrite(led, LOW);
        delay(200);
    }
    if(useEEPROM){
        //only the MobaBus storage, the EEPROM is shared with the sketch
        //(eg. MobaStation keeps its configuration there)
        uint16_t end = eepromStart + MOBABUS_EEPROM_SIZE;
        if(end > EEPROM.length()) end = EEPROM.length();
        for(uint16_t i = eepromStart; i < end; i++){
            EEPROM.update(i, 0);
        }
    }
    digitalWrite(led, HIGH);
    Serial.println("Reboot");
    delay(1000);
    wdt_enable(WDTO_15MS);
    while (true);
}