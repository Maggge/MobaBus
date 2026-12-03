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
#include "MobaBus_Hardware.h"
#if !MOBABUS_UNIVERSAL_BOARD
#include <avr/wdt.h>
#endif

#include "MobaBus_Storage.h"

#include "MobaBus_Protocol.h"

#include "MobaBus_Interface.h"
#include "MobaBus_CAN.h"
#include "MobaBus_FDCAN.h"

#include "MobaBus_Module.h"

#define MAX_BUS_INTERFACES 3

//module slots: 16 on the Arduinos (1 + 16 * 48 bytes of EEPROM), 32 on the universal board
//(STM32, RAM and EEPROM enough for 32 functions of the universal sketch)
#ifndef MAX_MODULES
#if MOBABUS_UNIVERSAL_BOARD
#define MAX_MODULES 32
#else
#define MAX_MODULES 16
#endif
#endif

//a bit per module slot (16 bits on a Nano: 32 bit shifts cost flash there)
#if MAX_MODULES > 16
typedef uint32_t MobaBus_SlotMask;
#else
typedef uint16_t MobaBus_SlotMask;
#endif

//busId of packets that were sent on this board (they are not routed again)
#define MOBABUS_LOCAL MAX_BUS_INTERFACES

//received and local packets wait here until loop() hands them out, one per call
//gap between the announces of a board: the command station passes each one on (MobaStation:
//~1.3 ms to the ESP), a burst overflows the two receive buffers of its MCP2515
#ifndef MOBABUS_ANNOUNCE_GAP
#define MOBABUS_ANNOUNCE_GAP 4
#endif

#ifndef MOBABUS_QUEUE_SIZE
#define MOBABUS_QUEUE_SIZE 8
#endif

//EEPROM storage: 1 marker byte, MODULE_MAX_CONFIG_SIZE bytes for every module slot
//(address, state), then MODULE_CV_SIZE bytes for the CVs of every module
//no button or no status LED (MobaBus with EEPROM)
#define MOBABUS_NO_PIN 255

//the last two bytes are the board id
#define MOBABUS_EEPROM_SIZE (1 + MAX_MODULES * (MODULE_MAX_CONFIG_SIZE + MODULE_CV_SIZE) + 2)

/**
 * Board that is configured over the bus (MobaBus_Universal): gets the BOARD_* packets
 * with its board id and answers DISCOVER with BOARD_ANNOUNCE
 */
class MobaBus_Board{
public:
    virtual void announceBoard() = 0;
    virtual void boardPkg(MobaBus_Packet *pkg) = 0;
    //called by every MobaBus::loop() (LEDs, buttons of the board)
    virtual void boardLoop() {}
};

class MobaBus{
private:
    MobaBus_Interface *bus[MAX_BUS_INTERFACES] = {NULL};
    bool routing = true;

    MobaBus_Module *modules[MAX_MODULES] = {NULL};
    uint8_t moduleCount = 0;

    uint16_t boardID = 0;
    MobaBus_Board *board = NULL;
    MobaBus_SlotMask configurable = 0;     //bit n = module n belongs to the board
    bool idChanged = false;         //new id after a collision, told with the next announces
    void loadBoardID();
    uint16_t makeBoardID(uint16_t old);
    //a packet of another board with our id: take a new one
    void checkBoardID(MobaBus_Packet *pkg);

    //DISCOVER is answered after a random wait (0..50 ms): boards that answer at the same
    //moment send identical CAN ids, and two boards with the same board id would not see each other
    bool discoverPending = false;
    MobaDevType discoverType = ALL;
    uint32_t discoverStart = 0;
    uint8_t discoverDelay = 0;
    //the announces go out one by one: 0 = board, 1..MAX_MODULES = module - 1, 255 = done
    uint8_t announceNext = 255;
    uint32_t announceAt = 0;
    void startDiscoverAnswer(MobaDevType type);
    void answerDiscover(MobaDevType type);
    void announceStep();

    MobaBus_Packet queue[MOBABUS_QUEUE_SIZE];
    uint8_t queueHead = 0;
    uint8_t queueCount = 0;
    bool enqueue(const MobaBus_Packet &pkg);
    void pollInterfaces();

    bool useEEPROM = false;
    uint16_t eepromStart = 0;

    uint8_t progPin = 0;
    MobaBus_FastPin progInput;
    uint8_t led = 0;

    //Return the milliseconds off pressing
    uint32_t lastChange = 0;
    bool pressed = false;
    //the button only counts after it was seen released once, a pin that is LOW
    //from the start (no button, wrong pin, motor shield brake pin) never resets
    bool progArmed = false;
    //how long the button was held before the last release, 0 = already taken
    uint32_t releasedAfter = 0;
    uint32_t progButton();
    uint32_t takeRelease();

    //the status LED is switched off by loop(), begin() does not wait for it
    uint32_t ledOnSince = 0;
    bool ledStartup = false;

    //non blocking addressing, one module at a time
    int8_t addressingId = -1;
    bool readdress = false;         //an addressed module is offered for a new address
    bool readdressTriggered = false;
    bool progMode = false;
    uint32_t progStart = 0;
    uint32_t lastBlink = 0;
    bool ledState = false;
    void setLed(bool on);
    void addressingLoop(MobaBus_Packet *pkg, bool received, uint32_t pressedFor);

    //button, status LED and the addressing with them: only the constructor with a button
    //sets this, sketches without button do not link that code (~1 KB on a Nano)
    bool (*button)(MobaBus *bus, uint8_t op, uint8_t id, MobaBus_Packet *pkg, bool received) = NULL;
    static bool buttonTask(MobaBus *bus, uint8_t op, uint8_t id, MobaBus_Packet *pkg, bool received);
    void buttonBegin();
    void buttonLoop(MobaBus_Packet *pkg, bool received);
    void startNextAddressing();
    void offerModule(int8_t from);
    void endAddressing();
    
public:
    /**
     * Instantiate MobaBus without EEPROM storage, the modules need an address
     * from the sketch (setAddress()) and keep no state over a restart.
     */
    MobaBus(void);

    /**
     * Instantiate MobaBus with EEPROM storage (turnout positions, light states, CVs), without
     * button and status LED: the modules get their address from the sketch or the command
     * station (MobaBus_Universal)
     * @param EEPROMstart first address of storage, MobaBus uses MOBABUS_EEPROM_SIZE bytes from here
     */
    MobaBus(uint16_t EEPROMstart);

    /**
     * Instantiate MobaBus with EEPROM storage (addresses of modules without sketch address,
     * turnout positions and light states)
     * @param EEPROMstart first address of storage, MobaBus uses MOBABUS_EEPROM_SIZE bytes from here
     * @param progPin for programming the modules, button to GND:
     *                module without address: hold 5s = programming mode
     *                normal operation: hold 5s = offer the modules for a new address,
     *                short press = next module
     *                hold 10s: the MobaBus storage is erased and the board reboots
     * @param statusLed shows the module that is addressed
     * MOBABUS_NO_PIN for progPin and statusLed: no button and no LED, eg. when all
     * modules get their address from the sketch and every pin is needed
     * Attention: 8 and 9 are the brake pins of the Arduino Motor Shield
     */
    MobaBus(uint16_t EEPROMstart, uint8_t progPin, uint8_t statusLed);

    /**
     * Attach a Bus Interface, begin() of the interface is called here
     * @return the id of the interface, 254 if the interface could not be initialized
     * (it is not attached then), 255 if there is no free slot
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
    int16_t getCVAddress(uint8_t moduleId);

    /**
     * Ask all modules on all buses (and on this board) for an ANNOUNCE:
     * type, address, data = type id, channels, module slot, MobaBus version
     */
    void discover();

    //announce module n: type id, channels, slot, version, board id, flags
    void announce(uint8_t id);
    //board and all modules announce themselves, one packet every MOBABUS_ANNOUNCE_GAP ms
    void announceAll();

    /**
     * Random id of this board, made at the first start and kept in the EEPROM
     * (without EEPROM new at every start). The command station addresses a
     * MobaBus_Universal board with it.
     */
    uint16_t getBoardID();
    //true until the announces after a new board id (collision) went out
    bool boardIDChanged();
    void attachBoard(MobaBus_Board *board);
    //module n belongs to the board (ANNOUNCE flag MOBABUS_ANNOUNCE_CONFIGURABLE)
    void setConfigurable(uint8_t id, bool on);
    uint8_t usedSlots();
    MobaBus_Module *module(uint8_t id);
    bool hasEEPROM();
    uint16_t getEEPROMStart();

    /**
     * Send a packet on all interfaces. Packets that start on this board are also
     * delivered to the modules of this board and returned by loop() (busId = MOBABUS_LOCAL),
     * so a command station can drive modules on its own pins.
     * @return number of interfaces the packet could not be sent on, 255 = invalid packet
     */
    uint8_t sendPkg(MobaBus_Packet *pkg);
    uint8_t sendPkg(MobaDevType type, uint16_t	addr, MobaCmd cmd, uint8_t len, uint8_t *data, int8_t skip = -1);
    uint8_t sendPkg(MobaDevType type, uint16_t	addr, uint8_t port, MobaCmd cmd, uint8_t len, uint8_t *data, int8_t skip = -1);

    void processPkg(MobaBus_Packet *pkg);

    /**
     * Must called before attaching modules
     * @param routing specifies if the packets are routed between different interfaces
     * you can set the Addresses here for first boot, if EEPROM used, or every boot if EEPROM not used!
     */
    void begin(bool routing=true, void (*firstboot)()=NULL);

    void loop();
    /**
     * @param pkg the next received or local packet
     * @return true if pkg was filled
     */
    bool loop(MobaBus_Packet *pkg);

    /**
     * Next packet of the queue (received or local), routed and delivered to the modules
     */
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
