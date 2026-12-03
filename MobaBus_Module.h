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
#include "MobaBus_Storage.h"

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

/*
  CV area of a module (MODULE_CV_SIZE bytes, behind the slots of all modules):
    [0..1]    bit i = module CV 33+i was written and overrides the sketch
    [2..13]   written values
    [14..25]  sketch values of these CVs, restored by CV8 = 8
    [26]      MODULE_CV_ADDRESS_MARK: [27..28] hold an address written with CV1/CV9
    [29]      type id of the module that wrote the area, for another type (changed sketch,
              old EEPROM content) the area is empty and the sketch values apply
*/
#define MODULE_CV_SIZE 32
#define MODULE_CV_OWNER 29
#define MODULE_MAX_CVS 12
#define MODULE_CV_ADDRESS_MARK 0xC9
//first module specific CV, the ones below follow the NMRA meaning where possible
#define MODULE_FIRST_CV 33

class MobaBus;

class MobaBus_Module{
private:
  //initialized here: modules created with new or as local objects had random values,
  //a random _address made MobaBus think the module was already addressed
  const __FlashStringHelper *_moduleName = NULL;
  uint8_t _moduleTypeID = 0;
  uint8_t _channels = 0;
  MobaDevType _type = ALL;
  uint16_t _address = 0;
  uint16_t _sketchAddress = 0;
  int16_t _storage = -1;
  int16_t _cvStorage = -1;
  int16_t _addressLow = -1;     //CV1 written, applied together with CV9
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

  /**
   * Called by the module (constructor or begin()), name with F("..."): the name stays in the flash
   */
  void init(const __FlashStringHelper *name, MobaDevType type, uint8_t typeID, uint8_t usedChannels);
  //release the hardware before the module is dropped (MobaBus_Universal builds the modules
  //again after a new configuration): eg. a servo stops its signal
  virtual void end() {}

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
   * Configuration variables, CV numbers as in the programming tools (CV1 = 1):
   *   CV1/CV9  address low/high byte, the new address is used after CV9 was written
   *   CV7      MobaBus version (read only)
   *   CV8      manufacturer 13 (DIY), write 8 = back to the values of the sketch
   *   CV30     type id of the module, CV31 number of addresses (read only)
   *   CV33...  settings of the module (cvCount(), getCV(), setCV())
   * Written values are stored (MobaBus with EEPROM) and win over the sketch until CV8 = 8.
   * @return MobaCvStatus
   */
  uint8_t readCV(uint16_t cv, uint8_t &value);
  uint8_t writeCV(uint16_t cv, uint8_t value);

  /**
   * Module specific CVs, index 0 = CV33. setCV() applies the value at once and returns
   * false if it is out of range.
   */
  virtual uint8_t cvCount() { return 0; }
  virtual bool getCV(uint8_t index, uint8_t &value) { return false; }
  virtual bool setCV(uint8_t index, uint8_t value) { return false; }

  /**
   * CV area of the module, set by MobaBus, -1 without EEPROM
   */
  void setCVStorage(int16_t eepromAddress);
  //apply the stored CVs, called by MobaBus after begin()
  void loadCVs();
  //address written with CV1/CV9, 0 = none
  uint16_t cvAddress();
private:
  bool cvAreaOwned();
  //take over the CV area before the first write, the values of another type are dropped
  void claimCVArea();
public:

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

  const __FlashStringHelper *moduleName();
  uint8_t usedChannels();
  MobaDevType getModuleType();
  uint8_t getModuleTypeID();
  uint16_t address();

  bool initialized();
};

#endif
