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

#ifndef __MOBABUS_FLICKER__
#define __MOBABUS_FLICKER__

#include "MobaBus.h"
#include "MobaBus_Module.h"
#include "MobaBus_LightOutput.h"

enum MobaBus_FlickerMode : uint8_t {
    FLICKER_CANDLE,     //calm, small changes and now and then a draught
    FLICKER_FIRE,       //strong and restless
};

/**
 * Candle or fire, needs dimmable outputs (PWM pin or PCA9685). A second output
 * flickers on its own, eg. a red LED next to the yellow one of a fire.
 * Address: one accessory, direction 1 = on. On/off survives a restart.
 */
class MobaBus_Flicker : public MobaBus_Module {
private:
    MobaBus_LightOutput out[2];
    uint8_t outCount;
    uint8_t mode;
    uint8_t brightness = 255;   //highest level
    uint8_t minLevel = 0;       //lowest level while it is on
    bool on = false;
    uint8_t level[2] = {0, 0};
    uint32_t lastStep[2] = {0, 0};
    uint16_t interval[2] = {0, 0};
    void step(uint8_t i);
    void report();
public:
    MobaBus_Flicker(MobaBus_LightOutput out, MobaBus_FlickerMode mode = FLICKER_CANDLE);
    MobaBus_Flicker(MobaBus_LightOutput out1, MobaBus_LightOutput out2, MobaBus_FlickerMode mode = FLICKER_FIRE);

    //highest brightness 0..255, the flame never gets darker than min
    void setBrightness(uint8_t max);
    void setBrightness(uint8_t min, uint8_t max);

    bool begin();
    void loop();
    void addressed() override;
    void processPkg(MobaBus_Packet *pkg);

    void setOn(bool on);
    bool isOn();

    //CV33 brightness max, CV34 mode (0 candle, 1 fire), CV35 brightness min
    uint8_t cvCount() override { return 3; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;
};

#endif
