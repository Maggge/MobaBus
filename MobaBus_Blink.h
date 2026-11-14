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

#ifndef __MOBABUS_BLINK__
#define __MOBABUS_BLINK__

#include "MobaBus.h"
#include "MobaBus_Module.h"
#include "MobaBus_LightOutput.h"

/**
 * Flashing light: one output, or two that flash alternately (level crossing).
 * With setFade() dimmable outputs fade in and out like a bulb.
 * Address: one accessory, direction 1 = on. On/off survives a restart.
 */
class MobaBus_Blink : public MobaBus_Module {
private:
    MobaBus_LightOutput out[2];
    uint8_t outCount;
    uint16_t period;
    uint16_t fade = 0;
    uint8_t maxLevel = 255;     //on phase
    uint8_t minLevel = 0;       //off phase, > 0 = the bulb glows on
    bool on = false;
    uint32_t start = 0;
    uint32_t lastUpdate = 0;
    uint8_t levelAt(uint32_t phase);
    void report();
public:
    /**
     * @param periodMs one full cycle: on for the first half, off for the second
     */
    MobaBus_Blink(MobaBus_LightOutput out, uint16_t periodMs = 1000);
    //alternately: a is on in the first half, b in the second
    MobaBus_Blink(MobaBus_LightOutput a, MobaBus_LightOutput b, uint16_t periodMs = 1000);

    //fade in/out time in ms like a bulb, 0 = hard switching
    void setFade(uint16_t fadeMs);
    //brightness of the on and the off phase (dimmable outputs), 0..255
    void setBrightness(uint8_t min, uint8_t max);

    bool begin();
    void loop();
    void addressed() override;
    void processPkg(MobaBus_Packet *pkg);

    void setOn(bool on);
    bool isOn();

    //CV33 period in 10 ms (2..255), CV34 fade in 10 ms,
    //CV35 brightness max (on phase), CV36 brightness min (off phase)
    uint8_t cvCount() override { return 4; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;
};

#endif
