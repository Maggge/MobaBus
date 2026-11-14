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
*/


#ifndef __MobaBus__
#define __MobaBus__

#include <Arduino.h>
#include <avr/wdt.h>

#include <EEPROM.h>	

#include "MobaBus_Protocol.h"

#include "MobaBus_Interface.h"
#include "MobaBus_CAN.h"

#include "MobaBus_Module.h"

#define MAX_BUS_INTERFACES 3

#define MAX_MODULES 10


//EEPROM storage: 1 marker byte, then MODULE_MAX_CONFIG_SIZE bytes for every module slot
#define MOBABUS_EEPROM_SIZE (1 + MAX_MODULES * MODULE_MAX_CONFIG_SIZE)

class MobaBus{
private:
    MobaBus_Interface *bus[MAX_BUS_INTERFACES] = {NULL};
    bool routing = true;

    MobaBus_Module *modules[MAX_MODULES] = {NULL};


    bool useEEPROM = false;
    uint16_t eepromStart = 0;

    uint8_t progPin = 0;
    uint8_t led = 0;

    //Return the milliseconds off pressing
    uint32_t lastChange = 0;
    bool pressed = false;
    //the button only counts after it was seen released once, a pin that is LOW
    //from the start (no button, wrong pin, motor shield brake pin) never resets
    bool progArmed = false;
    uint32_t progButton();

    //the status LED is switched off by loop(), begin() does not wait for it
    uint32_t ledOnSince = 0;
    bool ledStartup = false;

    //non blocking addressing, one module without address at a time
    int8_t addressingId = -1;
    bool progMode = false;
    uint32_t progStart = 0;
    uint32_t lastBlink = 0;
    bool ledState = false;
    void addressingLoop(MobaBus_Packet *pkg, bool received, uint32_t pressedFor);
    void startNextAddressing();

    bool loadConfig();
    bool saveConfig();
    
public:
    /**
     * Instantiate MobaBus without EEPROM storage (Modules not stores settings and addresses!);
     */
    MobaBus(void);

    /**
     * Instantiate MobaBus with EEPROM storage (Modules stores settings and addresses);
     * @param EEPROMstart first address of storage, MobaBus uses MOBABUS_EEPROM_SIZE bytes from here
     * @param progPin for programming the modules, button to GND. Hold 5s: programming mode,
     *                10s: the MobaBus storage is erased and the board reboots
     * @param statusLed 
     * Attention: 8 and 9 are the brake pins of the Arduino Motor Shield
     */
    MobaBus(uint16_t EEPROMstart, uint8_t progPin = 8, uint8_t statusLed = 9);

    /**
     * Attach a Bus Interface
     * @return the id of the interface, return 254 if initialize not successfull, 255 if no empty module slot
     */
    uint8_t attachInterface(MobaBus_Interface *interface);

    /**
     * Detach a Bus Interface
     * @return true if successfull
     */
    bool dettachInterface(MobaBus_Interface *interface);
    bool dettachInterface(uint8_t id);

    /**
     * Attach a Module
     * @return the id of the module, return 255 if not successfull
     */
    uint8_t attachModule(MobaBus_Module *module);

    bool attachModule(MobaBus_Module *module, uint8_t id);

    /**
     * Detach a Module
     * @return true if successfull
     */
    bool dettachModule(MobaBus_Module *module);
    bool dettachModule(uint8_t id);

    int16_t getEEPROMAddress(uint8_t moduleId);

    uint8_t sendPkg(MobaBus_Packet *pkg);
    uint8_t sendPkg(MobaDevType type, uint16_t	addr, MobaCmd cmd, uint8_t len, uint8_t *data, char skip = -1);
    uint8_t sendPkg(MobaDevType type, uint16_t	addr, uint8_t port, MobaCmd cmd, uint8_t len, uint8_t *data, char skip = -1);

    void processPkg(MobaBus_Packet *pkg);

    /**
     * Must called before attaching modules
     * @param routing specifies if the packets are routed between different interfaces
     * you can set the Addresses here for first boot, if EEPROM used, or every boot if EEPROM not used!
     */
    void begin(bool routing=true, void (*firstboot)()=NULL);

    void loop();
    bool loop(MobaBus_Packet *pkg);

    bool receive(MobaBus_Packet *pkg);

    /**
     * Start addressing a module, never blocks: the status LED blinks (feedback 1s,
     * accessory 0.5s, others 2s), hold the button 5s for the programming mode (fast
     * blinking, 30s), the next SET packet of the module type sets the address and it
     * is stored. Modules without address are addressed one after another by loop().
     * @return true if this module is (now) the one being addressed
     */
    bool addressModule(uint8_t id);

    //true while a module waits for its address
    bool addressing();

    /**
     * Erase the MobaBus storage (EEPROMstart .. EEPROMstart + MOBABUS_EEPROM_SIZE - 1)
     * and reboot. The rest of the EEPROM is not touched.
     */
    void reset();
};
#endif