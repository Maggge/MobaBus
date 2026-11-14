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

#ifndef __MOBA_BUS_MODULE__
#define __MOBA_BUS_MODULE__

#include <Arduino.h>
#include <EEPROM.h>

#include "MobaBus_Protocol.h"

#define MODULE_MAX_CONFIG_SIZE 16

/*
  EEPROM slot of a module (MODULE_MAX_CONFIG_SIZE bytes):
    [0]     type id of the module
    [1..2]  address
    [3]     MODULE_STATE_MARK when [4..5] hold a saved state
    [4..5]  state (eg. turnout position), written only when it changes
  The settings of a module (servo angles, times, ...) come from the sketch.
*/
#define MODULE_STATE_MARK 0x5A

class MobaBus;

class MobaBus_Module{
private:
  //initialized here: modules created with new or as local objects had random values,
  //a random _address made MobaBus think the module was already addressed
  String _moduleName;
  uint8_t _moduleTypeID = 0;
  uint8_t _channels = 0;
  MobaDevType _type = ALL;
  uint16_t _address = 0;
  uint16_t _sketchAddress = 0;
  int16_t _storage = -1;
  bool _intitialized = false;
public:

  uint8_t moduleID = 0;

  MobaBus *controller = NULL;

  bool useConfigStorage = false;

  /**
   * @return channels used
   */
  virtual bool begin()=0;
  virtual void loop()=0;
  virtual void processPkg(MobaBus_Packet *pkg)=0;

  /**
   * Called when the module got its address (from the sketch, the EEPROM or the
   * programming button). Modules report their state here so the command station knows it.
   */
  virtual void addressed() {}

  void init(String name, MobaDevType type, uint8_t typeID, uint8_t usedChannels);

  /**
   * Address of the module, set in the sketch before attachModule().
   * It wins over an address in the EEPROM. 0 = the module is addressed with the
   * programming button (MobaBus with EEPROM), eg. for one firmware on many boards.
   */
  void setAddress(uint16_t address);
  uint16_t sketchAddress();

  /**
   * @loadConf/storeConf
   * type id and address in the EEPROM slot of the module
   * @param eepromAddress where to store/load the conf
   * @return next EEProm index, -1 on failure;
   */
  virtual int loadConf(uint16_t eepromAddress);
  virtual int storeConf(uint16_t eepromAddress);

  /**
   * EEPROM slot of the module, set by MobaBus before begin(), -1 without EEPROM
   */
  void setStorage(int16_t eepromAddress);

  /**
   * Runtime state that survives a restart (turnout position, light on/off),
   * written only when it changes. Without EEPROM nothing is stored.
   */
  void saveState(uint16_t state);
  /**
   * @return the saved state, -1 if there is none
   */
  int32_t loadState();

  /**
      * Addresses the Module
      * @param first address of the module
      * @return the amount of used addresses
      */
  uint8_t programmAddress(uint16_t address);

  String moduleName();
  uint8_t usedChannels();
  MobaDevType getModuleType();
  uint8_t getModuleTypeID();
  uint16_t address();

  bool initialized();
};

#endif
