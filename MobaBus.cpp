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
#include "MobaBus_Log.h"
#include "MobaBus_LightOutput.h"
#include "MobaBus_BoardIO.h"

#ifdef __AVR__
extern char __heap_start;   //end of the variables, the RAM above is never written before the stack grows there
#endif

MobaBus::MobaBus(){
    useEEPROM = false;
}

    
MobaBus::MobaBus(uint16_t EEPROMstart){
    useEEPROM = true;
    eepromStart = EEPROMstart;
    progPin = MOBABUS_NO_PIN;
    led = MOBABUS_NO_PIN;
}

MobaBus::MobaBus(uint16_t EEPROMstart, uint8_t progPin, uint8_t statusLed){
    useEEPROM = true;
    eepromStart = EEPROMstart;
    this->progPin = progPin;
    led = statusLed;
    button = &MobaBus::buttonTask;
}

#define MOBABUS_BTN_BEGIN   0
#define MOBABUS_BTN_LOOP    1
#define MOBABUS_BTN_ADDRESS 2
#define MOBABUS_BTN_END     3

bool MobaBus::buttonTask(MobaBus *bus, uint8_t op, uint8_t id, MobaBus_Packet *pkg, bool received){
    switch(op){
        case MOBABUS_BTN_BEGIN: bus->buttonBegin(); return true;
        case MOBABUS_BTN_LOOP: bus->buttonLoop(pkg, received); return true;
        case MOBABUS_BTN_ADDRESS: return bus->addressModule(id);
        case MOBABUS_BTN_END: bus->endAddressing(); return true;
    }
    return false;
}

void MobaBus::buttonBegin(){
    if(progPin != MOBABUS_NO_PIN){
        pinMode(progPin, INPUT_PULLUP);
        progInput.attach(progPin);
        if(digitalRead(progPin) == LOW){
            MOBABUS_SERIAL.print(F("MobaBus: programming pin "));
            MOBABUS_SERIAL.print(progPin);
            MOBABUS_SERIAL.println(F(" is LOW at start, ignored until it is released"));
        }
    }
    if(led != MOBABUS_NO_PIN){
        pinMode(led, OUTPUT);
        //the LED shows the start for a second, loop() switches it off
        digitalWrite(led, HIGH);
        ledState = true;
        ledOnSince = millis();
        ledStartup = true;
    }
}

void MobaBus::buttonLoop(MobaBus_Packet *pkg, bool received){
    if(ledStartup && millis() - ledOnSince >= 1000){
        ledStartup = false;
        setLed(false);
    }
    uint32_t pressedFor = progButton();
    if(pressedFor >= 10000){
        reset();
    }
    if(!pressed){
        readdressTriggered = false;
    }
    else if(pressedFor >= 5000 && addressingId < 0 && !readdressTriggered){
        //normal operation: offer the modules for a new address
        readdressTriggered = true;
        offerModule(0);
    }
    if(addressingId >= 0){
        addressingLoop(pkg, received, pressedFor);
    }
}

uint8_t MobaBus::attachInterface(MobaBus_Interface *interface){
    for(uint8_t i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] == interface){
            return i;
        }
    }

    for(uint8_t i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] == NULL){
            //without hardware (eg. no CAN module) the interface would deliver random packets
            if(!interface->begin()){
                MOBABUS_SERIAL.println(F("MobaBus: interface not found, not attached"));
                return 254;
            }
            bus[i] = interface;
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
    if(id >= MAX_MODULES) return false;
    module->controller = this;
    module->moduleID = id;
    //before begin(), the module restores its saved state there
    module->setStorage(getEEPROMAddress(id));
    module->setCVStorage(getCVAddress(id));
    //CVs written over the bus win over the sketch, applied before begin()
    //so the module starts with them (a servo does not run to the sketch angle first)
    module->loadCVs();
    MOBABUS_SERIAL.print(F("Attach "));
    MOBABUS_SERIAL.print(module->moduleName());
    MOBABUS_SERIAL.print(F(" with ID "));
    MOBABUS_SERIAL.print(module->moduleID);
    MOBABUS_SERIAL.print(F("..."));
    if(!module->begin()){
        MOBABUS_SERIAL.println(F("Failed!"));
        return false;
    }
    if(modules[id] == NULL) moduleCount++;
    modules[id] = module;
    MOBABUS_SERIAL.println(F(" OK!"));

    if(module->cvAddress() != 0){
        //an address written with CV1/CV9 wins until CV8 = 8
        module->programmAddress(module->cvAddress());
    }
    else if(module->sketchAddress() != 0){
        //the sketch wins over the EEPROM
        module->programmAddress(module->sketchAddress());
        if(useEEPROM){
            module->storeConf(getEEPROMAddress(id));
        }
    }
    else if(useEEPROM){
        MOBABUS_SERIAL.print(F("Load config on EEPROM Addr "));
        MOBABUS_SERIAL.print(getEEPROMAddress(id));
        MOBABUS_SERIAL.print(F("...."));
        MOBABUS_SERIAL.println(module->loadConf(getEEPROMAddress(id)));
        if(!module->initialized()){
            //addressed in loop(), the other modules keep working meanwhile
            if(button == NULL) MOBABUS_SERIAL.println(F("No address yet"));
            else if(!button(this, MOBABUS_BTN_ADDRESS, id, NULL, false)){
                MOBABUS_SERIAL.println(F("No address yet, addressed after the current module"));
            }
        }
    }
    else{
        MOBABUS_SERIAL.println(F("No address: use setAddress() or MobaBus with EEPROM"));
    }
    if(module->initialized()){
        module->addressed();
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
                    MOBABUS_STORAGE.update(e, 0);
                }
                int16_t c = getCVAddress(i);
                for(uint16_t e = c; e < (uint16_t)c + MODULE_CV_SIZE; e++){
                    MOBABUS_STORAGE.update(e, 0);
                }
            }
            modules[i] = NULL;
            moduleCount--;
            if(addressingId == (int8_t)i && button != NULL) button(this, MOBABUS_BTN_END, i, NULL, false);
            return true;
        }
    }
    return false;
}

bool MobaBus::dettachModule(uint8_t id){
    if(id >= MAX_MODULES) return false;
    if(modules[id] != NULL) moduleCount--;
    modules[id] = NULL;
    if(addressingId == (int8_t)id && button != NULL) button(this, MOBABUS_BTN_END, id, NULL, false);
    return true;
}


int16_t MobaBus::getEEPROMAddress(uint8_t moduleId){
    if(!useEEPROM || moduleId >= MAX_MODULES) return -1;
    return eepromStart + 1 + ((moduleId) * MODULE_MAX_CONFIG_SIZE);
}

int16_t MobaBus::getCVAddress(uint8_t moduleId){
    if(!useEEPROM || moduleId >= MAX_MODULES) return -1;
    return eepromStart + 1 + MAX_MODULES * MODULE_MAX_CONFIG_SIZE + moduleId * MODULE_CV_SIZE;
}

void MobaBus::discover(){
    sendPkg(ALL, 0, DISCOVER, 0, NULL);
}

void MobaBus::announce(uint8_t id){
    if(id >= MAX_MODULES || modules[id] == NULL) return;
    MobaBus_Module *m = modules[id];
    uint8_t flags = 0;
    if(m->sketchAddress() != 0 && !(configurable & ((MobaBus_SlotMask)1 << id))) flags |= MOBABUS_ANNOUNCE_SKETCH_ADDRESS;
    if(configurable & ((MobaBus_SlotMask)1 << id)) flags |= MOBABUS_ANNOUNCE_CONFIGURABLE;
    if(idChanged) flags |= MOBABUS_ANNOUNCE_NEW_ID;
    uint8_t data[7] = {m->getModuleTypeID(), m->usedChannels(), id, MOBABUS_VERSION,
                       (uint8_t)(boardID >> 8), (uint8_t)boardID, flags};
    sendPkg(m->getModuleType(), m->address(), ANNOUNCE, 7, data);
}

void MobaBus::loadBoardID(){
    int16_t a = eepromStart + MOBABUS_EEPROM_SIZE - 2;
    if(useEEPROM) MOBABUS_STORAGE.get(a, boardID);
    if(boardID != 0 && boardID != 0xFFFF) return;
    boardID = makeBoardID(0);
    if(useEEPROM) MOBABUS_STORAGE.put(a, boardID);
}

uint16_t MobaBus::makeBoardID(uint16_t old){
    //boards with the same sketch start the same way: micros() is nearly equal and wired
    //analog inputs read constant values, so random() alone made the same id on two boards
    uint32_t h = micros() ^ ((uint32_t)old << 16);
#if MOBABUS_UNIVERSAL_BOARD
    //the unique id of the chip; no analogRead(): A0.. are IOs of the board
    h ^= MobaBus_chipId() ^ SysTick->VAL;
#elif defined(__AVR__)
    //the RAM content after power on is different on every chip
    char top;
    for(uint8_t *p = (uint8_t *)&__heap_start; p < (uint8_t *)&__heap_start + 256 && p < (uint8_t *)&top - 64; p++){
        h = h * 33 ^ *p;
    }
#endif
#if !MOBABUS_UNIVERSAL_BOARD
    for(uint8_t i = 0; i < 8; i++){
        h = h * 33 ^ analogRead(A0 + i) ^ micros();
    }
#endif
    uint16_t id;
    do{
        id = h ^ (h >> 16);
        h = h * 1103515245UL + 12345;
    }while(id == 0 || id == 0xFFFF || id == old);
    return id;
}

void MobaBus::checkBoardID(MobaBus_Packet *pkg){
    uint16_t other;
    if((pkg->meta.cmd == BOARD_ANNOUNCE || pkg->meta.cmd == BOARD_INFO) && pkg->len >= 2){
        other = ((uint16_t)pkg->data[0] << 8) | pkg->data[1];
    }
    else if(pkg->meta.cmd == ANNOUNCE && pkg->len >= 7){
        other = ((uint16_t)pkg->data[4] << 8) | pkg->data[5];
    }
    else return;
    if(other != boardID) return;
    boardID = makeBoardID(boardID);
    if(useEEPROM) MOBABUS_STORAGE.put(eepromStart + MOBABUS_EEPROM_SIZE - 2, boardID);
    idChanged = true;
    MOBABUS_SERIAL.print(F("Board id used twice, new id "));
    MOBABUS_SERIAL.println(boardID);
    //the board and its modules announce themselves again with the new id. A round that is still
    //running stops: its end would clear idChanged before the new round went out
    announceNext = 255;
    startDiscoverAnswer(ALL);
}

bool MobaBus::boardIDChanged(){
    return idChanged;
}

void MobaBus::startDiscoverAnswer(MobaDevType type){
    if(discoverPending && discoverType != type) type = ALL;
    discoverPending = true;
    discoverType = type;
    discoverStart = millis();
    //random() starts the same on every board, the time since the start does not
    discoverDelay = (uint8_t)((micros() >> 2) ^ boardID ^ (boardID >> 8)) % 51;
}

void MobaBus::answerDiscover(MobaDevType type){
    discoverType = type;
    announceNext = 0;
    announceAt = millis() - MOBABUS_ANNOUNCE_GAP;
}

void MobaBus::announceAll(){
    answerDiscover(ALL);
}

void MobaBus::announceStep(){
    while(announceNext <= MAX_MODULES){
        uint8_t n = announceNext++;
        if(n == 0){
            //a universal board also answers when no module is configured yet
            if(board == NULL || discoverType != ALL) continue;
            board->announceBoard();
        }
        else{
            //every module answers, also the ones without address (address 0)
            MobaBus_Module *m = modules[n - 1];
            if(m == NULL || (discoverType != ALL && discoverType != m->getModuleType())) continue;
            announce(n - 1);
        }
        announceAt = millis();
        return;
    }
    announceNext = 255;
    idChanged = false;
}

uint16_t MobaBus::getBoardID(){
    return boardID;
}

void MobaBus::attachBoard(MobaBus_Board *board){
    this->board = board;
}

void MobaBus::setConfigurable(uint8_t id, bool on){
    if(id >= MAX_MODULES) return;
    if(on) configurable |= ((MobaBus_SlotMask)1 << id);
    else configurable &= ~((MobaBus_SlotMask)1 << id);
}

uint8_t MobaBus::usedSlots(){
    return moduleCount;
}

MobaBus_Module *MobaBus::module(uint8_t id){
    return id < MAX_MODULES ? modules[id] : NULL;
}

bool MobaBus::hasEEPROM(){
    return useEEPROM;
}

uint16_t MobaBus::getEEPROMStart(){
    return eepromStart;
}

uint8_t MobaBus::sendPkg(MobaBus_Packet *pkg){
    return sendPkg(pkg->meta.type, pkg->meta.address, pkg->meta.port, pkg->meta.cmd, pkg->len, pkg->data, pkg->busId);
}

uint8_t MobaBus::sendPkg(MobaDevType type, uint16_t addr, MobaCmd cmd, uint8_t len, uint8_t *data, int8_t skip){
    return sendPkg(type, addr, 0, cmd, len, data, skip);
}

uint8_t MobaBus::sendPkg(MobaDevType type, uint16_t addr, uint8_t port, MobaCmd cmd, uint8_t len, uint8_t *data, int8_t skip){
    if(addr > 0x3FFF || port > 0x7F || len > 8) return 255;
    //number of interfaces the packet could not be sent on, 0 = ok
    //(err *= ... started with 0 and always returned 0)
    uint8_t err = 0;
    for (int i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] != NULL && i != skip){
            if(!bus[i]->Send(type, addr, port, cmd, len, data)) err++;
        }
    }
    //a packet that starts here (skip < 0) also reaches the modules of this board and
    //comes back to the sketch with loop(): a command station with local modules
    //switches them and gets their INFO. Routed packets (skip = their bus) are not repeated.
    if(skip < 0 && moduleCount > 0){
        MobaBus_Packet local;
        local.meta.type = type;
        local.meta.address = addr;
        local.meta.port = port;
        local.meta.cmd = cmd;
        local.busId = MOBABUS_LOCAL;
        local.len = len;
        for(uint8_t i = 0; i < len; i++) local.data[i] = data[i];
        enqueue(local);
    }
    return err;
}

bool MobaBus::enqueue(const MobaBus_Packet &pkg){
    if(queueCount >= MOBABUS_QUEUE_SIZE) return false;
    queue[(queueHead + queueCount) % MOBABUS_QUEUE_SIZE] = pkg;
    queueCount++;
    return true;
}

void MobaBus::pollInterfaces(){
    MobaBus_Packet pkg;
    for(int i = 0; i < MAX_BUS_INTERFACES; i++){
        if(bus[i] == NULL) continue;
        //take everything the interface has, the MCP2515 only buffers two messages
        while(queueCount < MOBABUS_QUEUE_SIZE && bus[i]->Receive(pkg)){
            pkg.busId = i;
            enqueue(pkg);
        }
    }
}

void MobaBus::begin(bool routing, void (*firstboot)()){
    this->routing = routing;
    loadBoardID();
    if(useEEPROM){
        if(button != NULL) button(this, MOBABUS_BTN_BEGIN, 0, NULL, false);
        if(MOBABUS_STORAGE.read(eepromStart) != 21){
            if(firstboot != NULL){
                firstboot();
            }
            MOBABUS_STORAGE.update(eepromStart, 21);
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
    if(discoverPending && millis() - discoverStart >= discoverDelay){
        discoverPending = false;
        answerDiscover(discoverType);
    }
    if(announceNext != 255 && millis() - announceAt >= MOBABUS_ANNOUNCE_GAP) announceStep();
    for(int i = 0; i < MAX_MODULES; i++){
        if(modules[i] != NULL && modules[i]->initialized()){
            modules[i]->loop();
        }
    }

    bool received = receive(pkg);
    if(button != NULL) button(this, MOBABUS_BTN_LOOP, 0, pkg, received);
    if(board != NULL) board->boardLoop();
    MobaBus_storageLoop();
    return received;
}

uint32_t MobaBus::progButton(){
    //progPin is not configured without EEPROM
    if(!useEEPROM || progPin == MOBABUS_NO_PIN) return 0;
    if(!progArmed){
        //a pin that is LOW from the start is no pressed button
        if(progInput.read()){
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
    else if(pressed && !progInput.read()){
        uint32_t t = millis() - lastChange;
        return t;
    }
    else if(!pressed && !progInput.read()){
        lastChange = millis();
        pressed = true;
        MOBABUS_SERIAL.println(F("Button pressed"));
    }
    else if(pressed && progInput.read()){
        pressed = false;
        releasedAfter = millis() - lastChange;
        lastChange = millis();
        MOBABUS_SERIAL.println(F("Button released"));
        return 0;
    }
    return 0;
}

uint32_t MobaBus::takeRelease(){
    uint32_t r = releasedAfter;
    releasedAfter = 0;
    return r;
}

bool MobaBus::receive(MobaBus_Packet *pkg){
    pollInterfaces();
    if(queueCount == 0) return false;
    *pkg = queue[queueHead];
    queueHead = (queueHead + 1) % MOBABUS_QUEUE_SIZE;
    queueCount--;
    if(routing && pkg->busId != MOBABUS_LOCAL){
        sendPkg(pkg);   //skips the bus it came from
    }
    if(pkg->busId != MOBABUS_LOCAL) checkBoardID(pkg);
    processPkg(pkg);
    return true;
}

void MobaBus::processPkg(MobaBus_Packet *pkg){
    if(pkg->meta.cmd == DISCOVER){
        startDiscoverAnswer(pkg->meta.type);
        return;
    }
    if(pkg->meta.cmd == BOARD_READ || pkg->meta.cmd == BOARD_WRITE){
        if(board != NULL && pkg->len >= 4 && (((uint16_t)pkg->data[0] << 8) | pkg->data[1]) == boardID){
            board->boardPkg(pkg);
        }
        return;
    }
    bool config = pkg->meta.cmd == CONFIG_READ || pkg->meta.cmd == CONFIG_WRITE;
    for(int i = 0; i < MAX_MODULES; i++){
        if(modules[i] != NULL){
            if(modules[i]->initialized() && pkg->meta.type == modules[i]->getModuleType() && pkg->meta.address >= modules[i]->address() && pkg->meta.address < modules[i]->address()+modules[i]->usedChannels()){
                if(config){
                    if(pkg->len < 2) continue;
                    uint16_t cv = ((uint16_t)pkg->data[0] << 8) | pkg->data[1];
                    uint8_t value = pkg->len > 2 ? pkg->data[2] : 0;
                    uint8_t status = CV_OK;
                    if(pkg->meta.cmd == CONFIG_WRITE){
                        if(pkg->len < 3) continue;
                        status = modules[i]->writeCV(cv, value);
                        //CV1/CV8/CV9 read back something else than written (pending low byte, manufacturer)
                        if(status == CV_OK && cv != 1 && cv != 8 && cv != 9){
                            status = modules[i]->readCV(cv, value);
                        }
                    }
                    else{
                        status = modules[i]->readCV(cv, value);
                    }
                    //answer with the address of the request, also after the address was changed
                    uint8_t data[4] = {pkg->data[0], pkg->data[1], value, status};
                    sendPkg(modules[i]->getModuleType(), pkg->meta.address, CONFIG_INFO, 4, data);
                }
                else{
                    modules[i]->processPkg(pkg);
                }
            }
        }
    }
}

bool MobaBus::addressModule(uint8_t id){
    if(!useEEPROM || id >= MAX_MODULES || modules[id] == NULL) return false;
    if(addressingId == (int8_t)id) return true;
    if(addressingId >= 0) return false;     //startNextAddressing() picks it up later
    addressingId = id;
    readdress = false;
    progMode = false;
    ledStartup = false;     //the addressing blinks the LED now
    lastBlink = millis();
    MOBABUS_SERIAL.print(F("Start Addressing of module "));
    MOBABUS_SERIAL.println(id);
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

void MobaBus::offerModule(int8_t from){
    //only modules without sketch address, the sketch address would win at the next start
    for(int8_t i = from; i < MAX_MODULES; i++){
        if(modules[i] != NULL && modules[i]->sketchAddress() == 0){
            addressingId = i;
            readdress = true;
            progMode = true;
            progStart = millis();
            ledStartup = false;
            MOBABUS_SERIAL.print(F("New address for module "));
            MOBABUS_SERIAL.print(i);
            MOBABUS_SERIAL.println(F(": switch it within 30s, short press = next module"));
            return;
        }
    }
    if(from == 0){
        MOBABUS_SERIAL.println(F("No module without sketch address"));
    }
    endAddressing();
}

void MobaBus::endAddressing(){
    addressingId = -1;
    readdress = false;
    progMode = false;
    setLed(false);
    startNextAddressing();
}

void MobaBus::setLed(bool on){
    if(!useEEPROM || led == MOBABUS_NO_PIN) return;
    if(on != ledState){
        ledState = on;
        digitalWrite(led, on);
    }
}

void MobaBus::addressingLoop(MobaBus_Packet *pkg, bool received, uint32_t pressedFor){
    MobaBus_Module *module = modules[addressingId];
    if(module == NULL || (!readdress && module->initialized())){
        //detached or addressed in another way in the meantime
        endAddressing();
        return;
    }

    uint32_t now = millis();
    if(readdress){
        //the number of the module: n short blinks, then a pause
        uint32_t n = addressingId + 1;
        uint32_t period = n * 400 + 1200;
        uint32_t phase = (now - progStart) % period;
        setLed(phase < n * 400 && (phase % 400) < 200);

        uint32_t r = takeRelease();
        if(r >= 50 && r < 1500){
            //short press: next module
            int8_t next = addressingId + 1;
            offerModule(next);
            if(addressingId < 0) MOBABUS_SERIAL.println(F("End of the module list"));
            return;
        }
    }
    else{
        uint16_t interval;
        switch (module->getModuleType()){
            case FEEDBACK:      interval = 1000; break;
            case ACCESSORIE:    interval = 500; break;
            default:            interval = 2000; break;
        }
        if(progMode) interval = 200;
        if(now - lastBlink >= interval){
            setLed(!ledState);
            lastBlink = now;
        }
        if(!progMode && pressedFor >= 5000){
            //holding on to 10s erases the storage, loop() takes care of that
            progMode = true;
            progStart = now;
            MOBABUS_SERIAL.println(F("Wait for Address"));
        }
    }

    if(progMode && now - progStart >= 30000){
        MOBABUS_SERIAL.println(F("Exit progmode"));
        if(readdress){
            endAddressing();    //the module keeps its address
            return;
        }
        progMode = false;
    }

    if(progMode && received && pkg->meta.type == module->getModuleType() && pkg->meta.cmd == MOBA_SET){
        if(module->programmAddress(pkg->meta.address) > 0){
            module->storeConf(getEEPROMAddress(addressingId));
            module->addressed();
            endAddressing();
        }
    }
}

void MobaBus::reset(){
    MOBABUS_SERIAL.println(F("Reset...."));
    for(int i = 0; i < 10; i++){
        setLed(true);
        delay(200);
        setLed(false);
        delay(200);
    }
    if(useEEPROM){
        //only the MobaBus storage, the EEPROM is shared with the sketch
        //(eg. MobaStation keeps its configuration there)
        uint16_t end = eepromStart + MOBABUS_EEPROM_SIZE;
        if(end > MOBABUS_STORAGE.length()) end = MOBABUS_STORAGE.length();
        for(uint16_t i = eepromStart; i < end; i++){
            MOBABUS_STORAGE.update(i, 0);
        }
    }
    setLed(true);
    MOBABUS_SERIAL.println(F("Reboot"));
    MobaBus_storageFlush();
    delay(1000);
#if MOBABUS_UNIVERSAL_BOARD
    NVIC_SystemReset();
#else
    wdt_enable(WDTO_15MS);
#endif
    while (true);
}
