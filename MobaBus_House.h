/**
  MobaBus Light Effects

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

#ifndef __MOBABUS_HOUSE__
#define __MOBABUS_HOUSE__

#include "MobaBus.h"
#include "MobaBus_Module.h"
#include "MobaBus_LightOutput.h"

#ifndef HOUSE_MAX_ROOMS
#define HOUSE_MAX_ROOMS 6
#endif

enum MobaBus_RoomType : uint8_t {
    ROOM_LIGHT,     //on/off at random times
    ROOM_TV,        //like ROOM_LIGHT, flickers like a TV while it is on (dimmable output)
};

/**
 * Lively house: one light that is always on while the house is on, plus rooms that
 * switch on and off at random times. Address: one accessory, direction 1 = on.
 * Switched on: the permanent light at once, the rooms one after another.
 * Switched off: the rooms go dark spread over the shutdown time, the permanent light last.
 * On/off survives a restart (MobaBus with EEPROM).
 */
class MobaBus_House : public MobaBus_Module {
private:
    struct Room {
        MobaBus_LightOutput out;
        uint8_t type;
        bool lit;
        uint32_t next;          //millis() of the next on/off
        uint16_t tvNext;        //low 16 bits of millis() of the next TV level
    };
    MobaBus_LightOutput main;
    Room rooms[HOUSE_MAX_ROOMS];
    uint8_t roomCount = 0;
    bool on = false;
    bool stopping = false;
    uint32_t switchedAt = 0;
    uint32_t lastCheck = 0;
    //seconds
    uint16_t onMin = 120, onMax = 900, offMin = 60, offMax = 1200;
    uint16_t startup = 60, shutdown = 180;
    uint8_t maxLevel = 255;     //lit rooms and the permanent light (dimmable outputs)
    uint8_t minLevel = 40;      //darkest scene of a TV
    void report();
    void light(MobaBus_LightOutput &out);
    static bool due(uint32_t now, uint32_t at);
    static uint32_t randomMs(uint16_t minSec, uint16_t maxSec);
public:
    /**
     * @param permanent light that is on while the house is on, MobaBus_LightOutput() = none
     */
    MobaBus_House(MobaBus_LightOutput permanent = MobaBus_LightOutput());

    //add a room before attachModule(), up to HOUSE_MAX_ROOMS
    bool addRoom(MobaBus_LightOutput out, MobaBus_RoomType type = ROOM_LIGHT);
    //how long a room stays lit / dark, random between min and max (seconds)
    void setRoomTimes(uint16_t onMinSec, uint16_t onMaxSec, uint16_t offMinSec, uint16_t offMaxSec);
    //the rooms come on within startupSec, go dark within shutdownSec
    void setSwitchTimes(uint16_t startupSec, uint16_t shutdownSec);
    //brightness 0..255 of the lights (max) and of the darkest TV scene (min)
    void setBrightness(uint8_t min, uint8_t max);

    bool begin();
    void loop();
    void addressed() override;
    void processPkg(MobaBus_Packet *pkg);

    void setOn(bool on);
    bool isOn();

    //in 10 s: CV33 lit min, CV34 lit max, CV35 dark min, CV36 dark max,
    //CV37 startup, CV38 shutdown; CV39 brightness max, CV40 brightness min (TV)
    uint8_t cvCount() override { return 8; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;
};

#endif
