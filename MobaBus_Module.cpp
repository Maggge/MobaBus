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

void MobaBus_Module::init(String name, MobaDevType type, uint8_t typeID, uint8_t usedChannels){
  _moduleName = name;
  _moduleTypeID = typeID;
  _channels = usedChannels;
  _type = type;
}

String MobaBus_Module::moduleName(){
  return _moduleName;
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
  Serial.print(F("Set address "));
  Serial.print(address);
  Serial.print(F("...."));
  if(address == 0) {
    Serial.println(F("Failed!"));
    return 0;
  }
  _address = address;
  _intitialized = true;
  Serial.println(F("OK!"));
  return _channels;
}

MobaDevType MobaBus_Module::getModuleType(){
  return _type;
}

uint8_t MobaBus_Module::getModuleTypeID(){
  return _moduleTypeID;
}

int MobaBus_Module::loadConf(uint16_t eepromAddress){
    if(EEPROM.read(eepromAddress) == _moduleTypeID){
        uint16_t addr;
        EEPROM.get(eepromAddress+1, addr);
        programmAddress(addr);
        return eepromAddress+3;
    }
    return -1;
}

int MobaBus_Module::storeConf(uint16_t eepromAddress){
    if(EEPROM.read(eepromAddress) != _moduleTypeID){
        //the slot belonged to another module type, its saved state is not ours
        EEPROM.update(eepromAddress + 3, 0);
    }
    EEPROM.update(eepromAddress, _moduleTypeID);
    EEPROM.put(eepromAddress+1, _address);
    return eepromAddress+3;
}

void MobaBus_Module::setStorage(int16_t eepromAddress){
    _storage = eepromAddress;
}

void MobaBus_Module::saveState(uint16_t state){
    if(_storage < 0) return;
    //the slot of another module type must not be used for our state
    if(EEPROM.read(_storage) != _moduleTypeID) EEPROM.update(_storage, _moduleTypeID);
    EEPROM.update(_storage + 3, MODULE_STATE_MARK);
    EEPROM.put(_storage + 4, state);     //put() uses update(), unchanged bytes are not written
}

int32_t MobaBus_Module::loadState(){
    if(_storage < 0) return -1;
    if(EEPROM.read(_storage) != _moduleTypeID || EEPROM.read(_storage + 3) != MODULE_STATE_MARK) return -1;
    uint16_t state;
    EEPROM.get(_storage + 4, state);
    return state;
}

uint16_t MobaBus_Module::address(){
    return _address;
}

bool MobaBus_Module::initialized(){
    return _intitialized;
}
