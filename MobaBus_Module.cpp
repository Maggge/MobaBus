/**
  MobaBus Module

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

#include "MobaBus_Module.h"
#include "MobaBus_Log.h"

void MobaBus_Module::init(const __FlashStringHelper *name, MobaDevType type, uint8_t typeID, uint8_t usedChannels){
  _moduleName = name;
  _moduleTypeID = typeID;
  _channels = usedChannels;
  _type = type;
}

const __FlashStringHelper *MobaBus_Module::moduleName(){
  return _moduleName != NULL ? _moduleName : F("Module");
}

uint8_t MobaBus_Module::usedChannels(){
  return _channels;
}

void MobaBus_Module::setAddress(uint16_t address){
  _sketchAddress = address;
}

uint16_t MobaBus_Module::sketchAddress(){
  return _sketchAddress;
}

uint8_t MobaBus_Module::programmAddress(uint16_t address){
  MOBABUS_SERIAL.print(F("Set address "));
  MOBABUS_SERIAL.print(address);
  MOBABUS_SERIAL.print(F("...."));
  if(address == 0) {
    MOBABUS_SERIAL.println(F("Failed!"));
    return 0;
  }
  _address = address;
  _intitialized = true;
  MOBABUS_SERIAL.println(F("OK!"));
  return _channels;
}

MobaDevType MobaBus_Module::getModuleType(){
  return _type;
}

uint8_t MobaBus_Module::getModuleTypeID(){
  return _moduleTypeID;
}

int MobaBus_Module::loadConf(uint16_t eepromAddress){
    if(MOBABUS_STORAGE.read(eepromAddress) == _moduleTypeID){
        uint16_t addr;
        MOBABUS_STORAGE.get(eepromAddress+1, addr);
        programmAddress(addr);
        return eepromAddress+3;
    }
    return -1;
}

int MobaBus_Module::storeConf(uint16_t eepromAddress){
    if(MOBABUS_STORAGE.read(eepromAddress) != _moduleTypeID){
        //the slot belonged to another module type, its saved state is not ours
        MOBABUS_STORAGE.update(eepromAddress + 3, 0);
    }
    MOBABUS_STORAGE.update(eepromAddress, _moduleTypeID);
    MOBABUS_STORAGE.put(eepromAddress+1, _address);
    return eepromAddress+3;
}

void MobaBus_Module::setStorage(int16_t eepromAddress){
    _storage = eepromAddress;
}

void MobaBus_Module::saveState(uint16_t state){
    if(_storage < 0) return;
    //the slot of another module type must not be used for our state
    if(MOBABUS_STORAGE.read(_storage) != _moduleTypeID) MOBABUS_STORAGE.update(_storage, _moduleTypeID);
    MOBABUS_STORAGE.update(_storage + 3, MODULE_STATE_MARK);
    MOBABUS_STORAGE.put(_storage + 4, state);     //put() uses update(), unchanged bytes are not written
}

int32_t MobaBus_Module::loadState(){
    if(_storage < 0) return -1;
    if(MOBABUS_STORAGE.read(_storage) != _moduleTypeID || MOBABUS_STORAGE.read(_storage + 3) != MODULE_STATE_MARK) return -1;
    uint16_t state;
    MOBABUS_STORAGE.get(_storage + 4, state);
    return state;
}

uint16_t MobaBus_Module::address(){
    return _address;
}

bool MobaBus_Module::initialized(){
    return _intitialized;
}

//----------------------   configuration variables   ----------------------------

void MobaBus_Module::setCVStorage(int16_t eepromAddress){
    _cvStorage = eepromAddress;
}

bool MobaBus_Module::cvAreaOwned(){
    return _cvStorage >= 0 && MOBABUS_STORAGE.read(_cvStorage + MODULE_CV_OWNER) == _moduleTypeID;
}

void MobaBus_Module::claimCVArea(){
    if(_cvStorage < 0 || cvAreaOwned()) return;
    MOBABUS_STORAGE.put(_cvStorage, (uint16_t)0);
    MOBABUS_STORAGE.update(_cvStorage + 26, 0);
    MOBABUS_STORAGE.update(_cvStorage + MODULE_CV_OWNER, _moduleTypeID);
}

uint16_t MobaBus_Module::cvAddress(){
    if(!cvAreaOwned() || MOBABUS_STORAGE.read(_cvStorage + 26) != MODULE_CV_ADDRESS_MARK) return 0;
    uint16_t a;
    MOBABUS_STORAGE.get(_cvStorage + 27, a);
    return a;
}

void MobaBus_Module::loadCVs(){
    if(!cvAreaOwned()) return;
    uint16_t mask;
    MOBABUS_STORAGE.get(_cvStorage, mask);
    if(mask == 0xFFFF) return;              //erased EEPROM
    for(uint8_t i = 0; i < cvCount() && i < MODULE_MAX_CVS; i++){
        if(mask & (1 << i)){
            setCV(i, MOBABUS_STORAGE.read(_cvStorage + 2 + i));
        }
    }
}

uint8_t MobaBus_Module::readCV(uint16_t cv, uint8_t &value){
    switch(cv){
        case 1: value = _address & 0xFF; return CV_OK;
        case 9: value = _address >> 8; return CV_OK;
        case 7: value = MOBABUS_VERSION; return CV_OK;
        case 8: value = MOBABUS_MANUFACTURER; return CV_OK;
        case 30: value = _moduleTypeID; return CV_OK;
        case 31: value = _channels; return CV_OK;
    }
    if(cv >= MODULE_FIRST_CV && cv < MODULE_FIRST_CV + cvCount()){
        return getCV(cv - MODULE_FIRST_CV, value) ? CV_OK : CV_UNKNOWN;
    }
    return CV_UNKNOWN;
}

uint8_t MobaBus_Module::writeCV(uint16_t cv, uint8_t value){
    switch(cv){
        case 1:
            //applied with CV9, the next command still comes to the old address
            _addressLow = value;
            return CV_OK;
        case 9:{
            uint16_t a = ((uint16_t)value << 8) | (_addressLow >= 0 ? _addressLow : (_address & 0xFF));
            _addressLow = -1;
            if(a == 0 || a > 0x3FFF) return CV_INVALID;
            programmAddress(a);
            if(_cvStorage >= 0){
                claimCVArea();
                MOBABUS_STORAGE.update(_cvStorage + 26, MODULE_CV_ADDRESS_MARK);
                MOBABUS_STORAGE.put(_cvStorage + 27, a);
            }
            if(_storage >= 0) storeConf(_storage);
            return CV_OK;
        }
        case 8:{
            if(value != 8) return CV_INVALID;
            //back to the sketch: restore the remembered sketch values, forget the CV address
            if(cvAreaOwned()){
                uint16_t mask;
                MOBABUS_STORAGE.get(_cvStorage, mask);
                if(mask != 0xFFFF){
                    for(uint8_t i = 0; i < cvCount() && i < MODULE_MAX_CVS; i++){
                        if(mask & (1 << i)) setCV(i, MOBABUS_STORAGE.read(_cvStorage + 14 + i));
                    }
                }
                MOBABUS_STORAGE.put(_cvStorage, (uint16_t)0);
                MOBABUS_STORAGE.update(_cvStorage + 26, 0);
            }
            if(_sketchAddress != 0 && _sketchAddress != _address){
                programmAddress(_sketchAddress);
                if(_storage >= 0) storeConf(_storage);
            }
            return CV_OK;
        }
        case 7:
        case 30:
        case 31:
            return CV_READONLY;
    }
    if(cv < MODULE_FIRST_CV || cv >= MODULE_FIRST_CV + cvCount()) return CV_UNKNOWN;
    uint8_t i = cv - MODULE_FIRST_CV;
    uint8_t before;
    if(!getCV(i, before)) return CV_UNKNOWN;
    if(!setCV(i, value)) return CV_INVALID;
    if(_cvStorage >= 0 && i < MODULE_MAX_CVS){
        claimCVArea();
        uint16_t mask;
        MOBABUS_STORAGE.get(_cvStorage, mask);
        if(mask == 0xFFFF) mask = 0;
        if(!(mask & (1 << i))){
            //first change of this CV: remember the sketch value for CV8 = 8
            MOBABUS_STORAGE.update(_cvStorage + 14 + i, before);
            mask |= (1 << i);
            MOBABUS_STORAGE.put(_cvStorage, mask);
        }
        MOBABUS_STORAGE.update(_cvStorage + 2 + i, value);
    }
    return CV_OK;
}
