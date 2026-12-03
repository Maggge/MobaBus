/**
  MobaBus universal board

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

#include "MobaBus_Universal.h"
#include "MobaBus_Log.h"
#include "MobaBus_Standard_IO.h"
#include "MobaBus_Light.h"
#include "MobaBus_Flicker.h"
#include "MobaBus_Blink.h"
#include "MobaBus_House.h"
#include "MobaBus_Servo.h"
#include <new>

//EEPROM of the configuration is initialized; another value per number of slots, the layout differs
#define UNI_MARK (UNI_SLOTS == 16 ? 0xB5 : 0xB6)

#if MOBABUS_UNIVERSAL_BOARD
static_assert(MOBABUS_EEPROM_SIZE + 2 + UNI_SLOTS * UNI_SLOT_REGS <= MOBABUS_EEPROM_MIRROR,
              "the configuration does not fit into the RAM copy of the EEPROM");
#endif

//per function: abilities every IO needs, lowest and highest number of IOs
static const uint8_t uniNeed[UNI_FUNCTIONS] PROGMEM = {
    0, UNI_CAP_OUT, UNI_CAP_PWM, UNI_CAP_PWM, UNI_CAP_PWM, UNI_CAP_OUT,
    UNI_CAP_OUT, UNI_CAP_OUT, UNI_CAP_SERVO, UNI_CAP_IN};
static const uint8_t uniMinIO[UNI_FUNCTIONS] PROGMEM = {0, 1, 1, 1, 1, 1, 2, 1, 1, 1};
static const uint8_t uniMaxIO[UNI_FUNCTIONS] PROGMEM = {0, 1, 1, 1, 2, 1, 2, 8, 1, 8};

MobaBus_Universal::MobaBus_Universal(MobaBus &bus)
    : bus(bus), pca{MobaBus_PCA9685(0x40, 1000), MobaBus_PCA9685(0x41, 1000)},
      mcp{MobaBus_MCP23017(0x20), MobaBus_MCP23017(0x21)} {
#if !MOBABUS_UNIVERSAL_BOARD
    //serial, CAN interrupt, SPI of the CAN module (CS 10), I2C of the PCA9685 (A4/A5)
    reserved = (1UL << 0) | (1UL << 1) | (1UL << 2) | (1UL << 10) | (1UL << 11) |
               (1UL << 12) | (1UL << 13) | (1UL << 18) | (1UL << 19);
#endif
    memset(active, 0, sizeof(active));
}

void MobaBus_Universal::reservePin(uint8_t pin){
    if(pin < 32) reserved |= 1UL << pin;
}

uint8_t MobaBus_Universal::capabilities(uint8_t io){
    if(io >= UNI_PCA_IO && io < UNI_PCA_IO + 16 * UNI_CHIPS){
        uint8_t b = (io - UNI_PCA_IO) / 16;
        if(!(chipsFound & (1 << b))) return 0;
        //MCP23017: digital only, GPA7/GPB7 of newer chips are no inputs
        if(io >= UNI_MCP_IO) return ((io - UNI_MCP_IO) & 7) == 7 ? UNI_CAP_OUT : UNI_CAP_IN | UNI_CAP_OUT;
        if(storage >= 0 && (MOBABUS_STORAGE.read(storage + 1) >> b) & 1) return UNI_CAP_SERVO;
        return UNI_CAP_OUT | UNI_CAP_PWM;
    }
    if(io >= 32 || (reserved & (1UL << io))) return 0;
#if MOBABUS_UNIVERSAL_BOARD
    if(io >= 1 && io <= MOBABUS_BOARD_IOS) return UNI_CAP_IN | UNI_CAP_OUT | UNI_CAP_PWM | UNI_CAP_SERVO;
    return 0;
#endif
    //Arduino Nano (ATmega328P), the host test uses the same pins
    if(io >= 3 && io <= 9){
        uint8_t c = UNI_CAP_IN | UNI_CAP_OUT | UNI_CAP_SERVO;
        if(io == 3 || io == 5 || io == 6 || io == 9) c |= UNI_CAP_PWM;
        return c;
    }
    if(io >= 14 && io <= 17) return UNI_CAP_IN | UNI_CAP_OUT | UNI_CAP_SERVO;
    if(io == 20 || io == 21) return UNI_CAP_IN | UNI_CAP_ANALOG;
    return 0;
}

uint8_t MobaBus_Universal::slotByte(uint8_t slot, uint8_t n){
    if(storage < 0) return n >= 1 && n <= UNI_IOS ? UNI_IO_NONE : 0;
    return MOBABUS_STORAGE.read(storage + 2 + slot * UNI_SLOT_REGS + n);
}

uint8_t MobaBus_Universal::ioCount(uint8_t slot){
    uint8_t n = 0;
    for(uint8_t i = 1; i <= UNI_IOS; i++){
        if(slotByte(slot, i) != UNI_IO_NONE) n++;
    }
    return n;
}

void *MobaBus_Universal::alloc(size_t size){
#ifndef __AVR__
    size = (size + 7) & ~(size_t)7;
#endif
    if(poolUsed + size > UNI_POOL_SIZE) return NULL;
    void *p = pool + poolUsed;
    poolUsed += size;
    return p;
}

MobaBus_LightOutput MobaBus_Universal::output(uint8_t io){
    if(io >= UNI_MCP_IO){
        uint8_t n = io - UNI_MCP_IO;
        return MobaBus_LightOutput(mcp[n / 16], n % 16);
    }
    if(io >= UNI_PCA_IO){
        uint8_t n = io - UNI_PCA_IO;
        return MobaBus_LightOutput(pca[n / 16], n % 16);
    }
#if MOBABUS_UNIVERSAL_BOARD
    return MobaBus_LightOutput(boardIO, io - 1);
#else
    return MobaBus_LightOutput(io);
#endif
}

void MobaBus_Universal::initStorage(){
    if(!bus.hasEEPROM()) return;
    storage = bus.getEEPROMStart() + MOBABUS_EEPROM_SIZE;
    if(MOBABUS_STORAGE.read(storage) == UNI_MARK) return;
    //first start: empty configuration, the slots of an earlier sketch are dropped
    MOBABUS_STORAGE.update(storage + 1, 0);
    for(uint8_t s = 0; s < UNI_SLOTS; s++){
        for(uint8_t n = 0; n < UNI_SLOT_REGS; n++){
            MOBABUS_STORAGE.update(storage + 2 + s * UNI_SLOT_REGS + n, n >= 1 && n <= UNI_IOS ? UNI_IO_NONE : 0);
        }
        MOBABUS_STORAGE.update(bus.getEEPROMAddress(s), 0);
        MOBABUS_STORAGE.update(bus.getCVAddress(s) + MODULE_CV_OWNER, 0);
    }
    MOBABUS_STORAGE.update(storage, UNI_MARK);
}

void MobaBus_Universal::begin(){
#if MOBABUS_UNIVERSAL_BOARD
    //expansion connector; the default pins of Wire (PA6/PA7) are IO 6 and 7
    Wire.setSDA(MOBABUS_PIN_SDA);
    Wire.setSCL(MOBABUS_PIN_SCL);
    pinMode(MOBABUS_PIN_IDENT, INPUT_PULLUP);
    digitalWrite(MOBABUS_PIN_LED_STATUS, HIGH);
    pinMode(MOBABUS_PIN_LED_STATUS, OUTPUT_OPEN_DRAIN);
    led(true);
    if(!MOBABUS_STORAGE.present()) MOBABUS_SERIAL.println(F("Universal board: no EEPROM, the configuration is lost at reset"));
    if(!MobaBus_clockFromCrystal()) MOBABUS_SERIAL.println(F("Universal board: crystal did not start, CAN timing from HSI"));
#endif
    bus.attachBoard(this);
    initStorage();
    if(storage < 0){
        MOBABUS_SERIAL.println(F("MobaBus_Universal needs MobaBus with EEPROM"));
        return;
    }
    for(uint8_t s = 0; s < UNI_SLOTS; s++) active[s] = slotByte(s, 0);
    rebuild();
    MOBABUS_SERIAL.print(F("Board id "));
    MOBABUS_SERIAL.print(bus.getBoardID());
    MOBABUS_SERIAL.print(F(", status "));
    MOBABUS_SERIAL.println(status);
}

void MobaBus_Universal::teardown(){
    for(uint8_t s = 0; s < UNI_SLOTS; s++){
        MobaBus_Module *m = bus.module(s);
        if(m == NULL) continue;
        m->end();
        bus.dettachModule(s);
        bus.setConfigurable(s, false);
    }
    //outputs off, inputs without pull-up
    for(uint8_t p = 0; p < 32; p++){
        if(pinsUsed & (1UL << p)){
#if MOBABUS_UNIVERSAL_BOARD
            boardIO.release(p - 1);
#else
            digitalWrite(p, LOW);
            pinMode(p, INPUT);
#endif
        }
    }
    for(uint8_t b = 0; b < UNI_PCA_BOARDS; b++){
        if(chipsFound & (1 << b)) pca[b].allOff();
    }
    for(uint8_t b = 0; b < UNI_MCP_CHIPS; b++){
        if(chipsFound & (4 << b)) mcp[b].reset();
    }
    pinsUsed = 0;
    poolUsed = 0;
}

uint8_t MobaBus_Universal::check(uint8_t slot, uint8_t function, uint32_t &pins, uint16_t *channels, bool timer1Free){
    if(function >= UNI_FUNCTIONS) return BOARD_INVALID;
    uint8_t n = ioCount(slot);
    if(n < pgm_read_byte(&uniMinIO[function]) || n > pgm_read_byte(&uniMaxIO[function])) return BOARD_IO_COUNT;
    uint16_t address = slotByte(slot, 11) | ((uint16_t)slotByte(slot, 12) << 8);
    if(address > 0x3FFF) return BOARD_INVALID;
    uint8_t tv = slotByte(slot, 9);
    uint8_t group = 0;          //sensor: all inputs on the Arduino or all on one MCP23017
    for(uint8_t i = 0; i < UNI_IOS; i++){
        uint8_t io = slotByte(slot, i + 1);
        if(io == UNI_IO_NONE) continue;
        uint8_t g = io < UNI_MCP_IO ? 1 : 2 + (io - UNI_MCP_IO) / 16;
        if(function == UNI_SENSOR && group && g != group) return BOARD_IO_UNSUITED;
        group = g;
        uint8_t need = pgm_read_byte(&uniNeed[function]);
        if(function == UNI_HOUSE && (tv & (1 << i))) need |= UNI_CAP_PWM;     //a TV flickers
        uint8_t caps = capabilities(io);
        if(caps == 0 || (caps & need) != need) return BOARD_IO_UNSUITED;
        if(io >= UNI_PCA_IO){
            uint8_t b = (io - UNI_PCA_IO) / 16;
            uint16_t bit = 1 << ((io - UNI_PCA_IO) % 16);
            if(channels[b] & bit) return BOARD_IO_TWICE;
            channels[b] |= bit;
        }
        else{
#if !MOBABUS_UNIVERSAL_BOARD
            //the Servo library takes timer 1, analogWrite() on 9 and 10 stops working
            if((need & UNI_CAP_PWM) && (io == 9 || io == 10) && !timer1Free) return BOARD_TIMER;
#endif
            if(pins & (1UL << io)) return BOARD_IO_TWICE;
            pins |= 1UL << io;
        }
    }
    return BOARD_OK;
}

MobaBus_Module *MobaBus_Universal::create(uint8_t slot, uint8_t function){
    uint8_t io[UNI_IOS];
    uint8_t tv = slotByte(slot, 9);
    uint8_t p2 = slotByte(slot, 10);
    uint8_t n = 0;
    uint8_t tvRooms = 0;        //bit = room of the compacted list is a TV
    for(uint8_t i = 0; i < UNI_IOS; i++){
        uint8_t x = slotByte(slot, i + 1);
        if(x == UNI_IO_NONE) continue;
        if(tv & (1 << i)) tvRooms |= 1 << n;
        io[n++] = x;
    }
    void *p;
    switch(function){
        case UNI_DIGITAL:
            if((p = alloc(sizeof(MobaBus_Output))) == NULL) return NULL;
            return new(p) MobaBus_Output(output(io[0]));
        case UNI_LED:
            if((p = alloc(sizeof(MobaBus_Light))) == NULL) return NULL;
            return new(p) MobaBus_Light(output(io[0]));
        case UNI_CANDLE:
        case UNI_FIRE:
            if((p = alloc(sizeof(MobaBus_Flicker))) == NULL) return NULL;
            if(n == 2) return new(p) MobaBus_Flicker(output(io[0]), output(io[1]), FLICKER_FIRE);
            return new(p) MobaBus_Flicker(output(io[0]), function == UNI_FIRE ? FLICKER_FIRE : FLICKER_CANDLE);
        case UNI_BLINK:
            if((p = alloc(sizeof(MobaBus_Blink))) == NULL) return NULL;
            return new(p) MobaBus_Blink(output(io[0]));
        case UNI_ALTERNATE:
            if((p = alloc(sizeof(MobaBus_Blink))) == NULL) return NULL;
            return new(p) MobaBus_Blink(output(io[0]), output(io[1]));
        case UNI_HOUSE:{
            if((p = alloc(sizeof(MobaBus_House))) == NULL) return NULL;
            bool permanent = p2 & 1;
            MobaBus_House *h = new(p) MobaBus_House(permanent ? output(io[0]) : MobaBus_LightOutput());
            for(uint8_t i = permanent ? 1 : 0; i < n; i++){
                h->addRoom(output(io[i]), (tvRooms & (1 << i)) ? ROOM_TV : ROOM_LIGHT);
            }
            return h;
        }
        case UNI_SERVO:
            if((p = alloc(sizeof(MobaBus_Servo))) == NULL) return NULL;
            if(io[0] >= UNI_PCA_IO){
                uint8_t c = io[0] - UNI_PCA_IO;
                return new(p) MobaBus_Servo(pca[c / 16], c % 16, 70, 110, 235, 500);
            }
#if MOBABUS_UNIVERSAL_BOARD
            return new(p) MobaBus_Servo(MobaBus_BoardIO::pin(io[0] - 1), 70, 110, 235, 500);
#else
            return new(p) MobaBus_Servo(io[0], 70, 110, 235, 500);
#endif
        case UNI_SENSOR:{
            if((p = alloc(sizeof(MobaBus_Sensor))) == NULL) return NULL;
            uint8_t pin[8];
            if(io[0] >= UNI_MCP_IO){
                uint8_t b = (io[0] - UNI_MCP_IO) / 16;
                for(uint8_t i = 0; i < 8; i++) pin[i] = i < n ? io[i] - UNI_MCP_IO - 16 * b : MOBABUS_NO_PIN;
                return new(p) MobaBus_Sensor(mcp[b], pin[0], pin[1], pin[2], pin[3], pin[4], pin[5], pin[6], pin[7], !(p2 & 1));
            }
#if MOBABUS_UNIVERSAL_BOARD
            //read through the IO driver: pin 0 is an IO there, MOBABUS_NO_PIN = unused
            for(uint8_t i = 0; i < 8; i++) pin[i] = i < n ? io[i] - 1 : MOBABUS_NO_PIN;
            return new(p) MobaBus_Sensor(boardIO, pin[0], pin[1], pin[2], pin[3], pin[4], pin[5], pin[6], pin[7], !(p2 & 1));
#else
            for(uint8_t i = 0; i < 8; i++) pin[i] = i < n ? io[i] : 0;
            return new(p) MobaBus_Sensor(pin[0], pin[1], pin[2], pin[3], pin[4], pin[5], pin[6], pin[7], !(p2 & 1));
#endif
        }
    }
    return NULL;
}

uint8_t MobaBus_Universal::rebuild(){
    teardown();
    if(storage < 0) return BOARD_INVALID;
    chipsFound = 0;
    for(uint8_t b = 0; b < UNI_PCA_BOARDS; b++){
        bool servo = (MOBABUS_STORAGE.read(storage + 1) >> b) & 1;
        pca[b].setFrequency(servo ? 50 : 1000);
        if(pca[b].present()){
            chipsFound |= 1 << b;
            pca[b].begin();
            pca[b].allOff();
        }
    }
    for(uint8_t b = 0; b < UNI_MCP_CHIPS; b++){
        if(mcp[b].present()){
            chipsFound |= 4 << b;
            mcp[b].reset();
        }
    }
    bool timer1Free = true;
    for(uint8_t s = 0; s < UNI_SLOTS; s++){
        if(slotByte(s, 0) == UNI_SERVO){
            for(uint8_t i = 1; i <= UNI_IOS; i++){
                uint8_t io = slotByte(s, i);
                if(io != UNI_IO_NONE && io < UNI_PCA_IO) timer1Free = false;
            }
        }
    }
    status = BOARD_OK;
    errorSlot = 255;
    uint32_t pins = 0;
#if MOBABUS_UNIVERSAL_BOARD
    uint8_t pinServos = 0;
#endif
    uint16_t channels[UNI_CHIPS] = {0, 0, 0, 0};
    for(uint8_t s = 0; s < UNI_SLOTS; s++){
        uint8_t f = slotByte(s, 0);
        if(f != active[s]){
            //another function: the state and the CVs of the old one do not fit
            MOBABUS_STORAGE.update(bus.getEEPROMAddress(s), 0);
            MOBABUS_STORAGE.update(bus.getCVAddress(s) + MODULE_CV_OWNER, 0);
            active[s] = f;
        }
        if(f == UNI_NONE) continue;
        uint32_t p = pins;
        uint16_t c[UNI_CHIPS];
        memcpy(c, channels, sizeof(c));
        uint8_t st = check(s, f, p, c, timer1Free);
#if MOBABUS_UNIVERSAL_BOARD
        //the Servo library has MAX_SERVOS channels: a servo beyond them would stand still without a word
        bool pinServo = false;
        for(uint8_t i = 1; f == UNI_SERVO && i <= UNI_IOS; i++){
            uint8_t io = slotByte(s, i);
            if(io != UNI_IO_NONE){
                pinServo = io < UNI_PCA_IO;
                break;
            }
        }
        if(st == BOARD_OK && pinServo && pinServos >= MAX_SERVOS) st = BOARD_SERVOS;
#endif
        MobaBus_Module *m = NULL;
        if(st == BOARD_OK){
            m = create(s, f);
            if(m == NULL) st = BOARD_POOL_FULL;
        }
        if(st != BOARD_OK){
            //the other slots are built anyway
            if(status == BOARD_OK){
                status = st;
                errorSlot = s;
            }
            continue;
        }
        pins = p;
        memcpy(channels, c, sizeof(c));
#if MOBABUS_UNIVERSAL_BOARD
        if(pinServo) pinServos++;
#endif
        uint16_t address = slotByte(s, 11) | ((uint16_t)slotByte(s, 12) << 8);
        //without address the module waits, an address of an earlier configuration must not come back
        if(address == 0) MOBABUS_STORAGE.update(bus.getEEPROMAddress(s), 0);
        m->setAddress(address);
        bus.setConfigurable(s, true);
        bus.attachModule(m, s);
    }
    pinsUsed = pins;
    return status;
}

uint8_t MobaBus_Universal::readReg(uint16_t reg, uint8_t &value){
    if(reg >= UNI_REG_CAPS && reg < UNI_REG_CAPS + 256){
        value = capabilities(reg - UNI_REG_CAPS);
        return BOARD_OK;
    }
    if(reg >= UNI_REG_SLOTS && reg < UNI_REG_SLOTS + UNI_SLOTS * UNI_SLOT_REGS){
        if(storage < 0) return BOARD_INVALID;
        uint16_t i = reg - UNI_REG_SLOTS;
        value = slotByte(i / UNI_SLOT_REGS, i % UNI_SLOT_REGS);
        return BOARD_OK;
    }
    switch(reg){
        case 0: value = status; return BOARD_OK;
        case 1:
        case 2:
            if(storage < 0) return BOARD_INVALID;
            value = (MOBABUS_STORAGE.read(storage + 1) >> (reg - 1)) & 1;
            return BOARD_OK;
        case 3: value = chipsFound; return BOARD_OK;
        case 4: value = UNI_SLOTS; return BOARD_OK;
        case 5: value = UNI_VERSION; return BOARD_OK;
        case 6: value = errorSlot; return BOARD_OK;
        case 7: value = (uint32_t)(UNI_POOL_SIZE - poolUsed) * 100 / UNI_POOL_SIZE; return BOARD_OK;
#if MOBABUS_UNIVERSAL_BOARD
        case 8: value = UNI_HW_BOARD; return BOARD_OK;
        case 9:{
            int32_t left = identifying ? (int32_t)(identUntil - millis()) : 0;
            if(left < 0) left = 0;
            value = left > 255000 ? 255 : (left + 999) / 1000;
            return BOARD_OK;
        }
#else
        case 8: value = UNI_HW_ARDUINO; return BOARD_OK;
#endif
    }
    return BOARD_UNKNOWN;
}

uint8_t MobaBus_Universal::writeReg(uint16_t reg, uint8_t value){
#if MOBABUS_UNIVERSAL_BOARD
    if(reg == 9){
        identifying = value > 0;
        identUntil = millis() + (uint32_t)value * 1000;
        return BOARD_OK;
    }
#endif
    if(storage < 0) return BOARD_INVALID;
    if(reg >= UNI_REG_SLOTS && reg < UNI_REG_SLOTS + UNI_SLOTS * UNI_SLOT_REGS){
        uint16_t i = reg - UNI_REG_SLOTS;
        if(i % UNI_SLOT_REGS == 0 && value >= UNI_FUNCTIONS) return BOARD_INVALID;
        //checked when the configuration is taken
        MOBABUS_STORAGE.update(storage + 2 + i, value);
        return BOARD_OK;
    }
    switch(reg){
        case 0:
            if(value != 1) return BOARD_INVALID;
            return rebuild();
        case 1:
        case 2:{
            if(value > 1) return BOARD_INVALID;
            uint8_t m = MOBABUS_STORAGE.read(storage + 1);
            uint8_t bit = 1 << (reg - 1);
            MOBABUS_STORAGE.update(storage + 1, value ? (m | bit) : (m & ~bit));
            return BOARD_OK;
        }
        case 3: case 4: case 5: case 6: case 7: case 8:
            return BOARD_READONLY;
    }
    if(reg >= UNI_REG_CAPS && reg < UNI_REG_CAPS + 256) return BOARD_READONLY;
    return BOARD_UNKNOWN;
}

void MobaBus_Universal::announceBoard(){
    uint16_t id = bus.getBoardID();
    uint8_t configured = 0;
    for(uint8_t s = 0; s < UNI_SLOTS; s++){
        if(slotByte(s, 0) != UNI_NONE) configured++;
    }
    uint8_t data[8] = {(uint8_t)(id >> 8), (uint8_t)id, UNI_VERSION, bus.usedSlots(), configured, UNI_SLOTS,
                       (uint8_t)((uint32_t)(UNI_POOL_SIZE - poolUsed) * 100 / UNI_POOL_SIZE),
                       (uint8_t)(bus.boardIDChanged() ? MOBABUS_BOARD_NEW_ID : 0)};
#if MOBABUS_UNIVERSAL_BOARD
    if(identFlag) data[7] |= MOBABUS_BOARD_IDENT;
    identFlag = false;
#endif
    bus.sendPkg(ALL, 0, BOARD_ANNOUNCE, 8, data);
}

void MobaBus_Universal::boardPkg(MobaBus_Packet *pkg){
    uint16_t reg = ((uint16_t)pkg->data[2] << 8) | pkg->data[3];
    uint8_t out[8] = {pkg->data[0], pkg->data[1], pkg->data[2], pkg->data[3], BOARD_OK};
    uint8_t len = 5;
    uint8_t st = BOARD_OK;
    bool taken = false;
    if(pkg->meta.cmd == BOARD_READ){
        uint8_t count = pkg->len >= 5 ? pkg->data[4] : 1;
        if(count < 1) count = 1;
        if(count > 3) count = 3;
        for(uint8_t i = 0; i < count && st == BOARD_OK; i++){
            uint8_t v = 0;
            st = readReg(reg + i, v);
            if(st == BOARD_OK) out[len++] = v;
        }
    }
    else{
        uint8_t count = pkg->len - 4;
        if(count < 1 || count > 4) return;
        for(uint8_t i = 0; i < count && st == BOARD_OK; i++){
            if(reg + i == 0) taken = true;
            st = writeReg(reg + i, pkg->data[4 + i]);
        }
        if(taken){
            //status of the new configuration and the slot of the first error
            out[len++] = status;
            out[len++] = errorSlot;
        }
        else if(st == BOARD_OK){
            for(uint8_t i = 0; i < count && i < 3; i++){
                uint8_t v = 0;
                readReg(reg + i, v);
                out[len++] = v;
            }
        }
    }
    out[4] = st;
    bus.sendPkg(ALL, 0, BOARD_INFO, len, out);
    if(taken) bus.announceAll();
}

#if MOBABUS_UNIVERSAL_BOARD

#define UNI_IDENT_SHORT_MS   2000       //a press up to this is "show the board"
#define UNI_IDENT_WARN_MS    5000       //from here the Status LED flickers
#define UNI_IDENT_RESET_MS  10000       //factory reset

void MobaBus_Universal::led(bool on){
    if(on == ledOn) return;
    ledOn = on;
    digitalWrite(MOBABUS_PIN_LED_STATUS, on ? LOW : HIGH);
}

void MobaBus_Universal::factoryReset(){
    MOBABUS_SERIAL.println(F("Ident held 10 s: factory reset"));
    //the configuration of the board, then the MobaBus storage (addresses, states, CVs, board id)
    if(storage >= 0) MOBABUS_STORAGE.update(storage, 0);
    teardown();
    bus.reset();
}

void MobaBus_Universal::boardLoop(){
    uint32_t now = millis();
    bool raw = digitalRead(MOBABUS_PIN_IDENT) == LOW;
    if(raw != buttonRaw){
        buttonRaw = raw;
        buttonChange = now;
    }
    if(raw != buttonDown && now - buttonChange >= 30){
        buttonDown = raw;
        if(buttonDown) buttonSince = now;
        else if(now - buttonSince < UNI_IDENT_SHORT_MS){
            //show the board in the web interface, the LED blinks as an answer
            MOBABUS_SERIAL.println(F("Ident"));
            identFlag = true;
            announceBoard();
            identifying = true;
            identUntil = now + 3000;
        }
    }
    uint32_t held = buttonDown ? now - buttonSince : 0;
    if(held >= UNI_IDENT_RESET_MS) factoryReset();

    if(identifying && (int32_t)(identUntil - now) <= 0) identifying = false;
    if(held >= UNI_IDENT_WARN_MS) led((now / 50) & 1);
    else if(identifying) led((now / 125) & 1);
    //configuration error or no EEPROM: slow blinking, otherwise on
    else if(status != BOARD_OK || !MOBABUS_STORAGE.present()) led((now / 500) & 1);
    else led(true);
}

#else

void MobaBus_Universal::boardLoop(){
}

#endif
