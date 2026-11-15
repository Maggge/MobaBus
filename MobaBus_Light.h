/**
  MobaBus dimmable light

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

#ifndef __MOBABUS_LIGHT__
#define __MOBABUS_LIGHT__

#include "MobaBus.h"
#include "MobaBus_Module.h"
#include "MobaBus_LightOutput.h"

/**
 * Dimmable light (LED) on an accessory address: direction 1 = on, 0 = off.
 * It fades between the off and the on brightness like a bulb if a fade time is set.
 * An output without PWM is simply switched.
 */
class MobaBus_Light : public MobaBus_Module {
private:
    MobaBus_LightOutput out;
    uint8_t maxLevel = 255;     //brightness while on
    uint8_t minLevel = 0;       //brightness while off, > 0 = glows on
    uint16_t fade = 0;          //ms from off to on
    bool on = false;
    uint8_t pos = 0;            //0 = off .. 255 = on, moves during the fade
    uint32_t lastStep = 0;
    void apply();
    void report();
public:
    MobaBus_Light(MobaBus_LightOutput out);
    //brightness off and on, 0..255
    void setBrightness(uint8_t min, uint8_t max);
    //time from off to on in ms, 0 = at once
    void setFade(uint16_t fadeMs);

    bool begin();
    void loop();
    void end() override;
    void addressed() override;
    void processPkg(MobaBus_Packet *pkg);
    void setOn(bool on);
    bool isOn();

    //CV33 brightness on, CV34 brightness off, CV35 fade in 10 ms
    uint8_t cvCount() override { return 3; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;
};

#endif
