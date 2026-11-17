/**
  MobaBus Light Output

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

#ifndef __MOBABUS_LIGHT_OUTPUT__
#define __MOBABUS_LIGHT_OUTPUT__

#include <Arduino.h>

/**
 * Chip with dimmable channels, eg. MobaBus_PCA9685. Outputs only use this interface,
 * so the code of a driver is only linked into sketches that create one.
 */
class MobaBus_LedDriver{
public:
    //called by every output, the driver initializes itself only once
    virtual void begin() = 0;
    //value 0..4095
    virtual void setChannel(uint8_t channel, uint16_t value, bool inverted) = 0;
    //servo pulse in microseconds, 0 = no signal (drivers that can drive servos)
    virtual void setPulseUs(uint8_t channel, uint16_t us) {}
    //false for chips that only switch (MCP23017): the outputs are on from level 128
    virtual bool dimmable() { return true; }
};

/**
 * Output for lights: an Arduino pin, a channel of a PCA9685 board or a pin of a MCP23017.
 * Levels are perceived brightness (0..255) and gamma corrected, so dimming and
 * flickering look natural. Unchanged levels are not written again.
 */
class MobaBus_LightOutput{
private:
    uint8_t pin = 255;
    MobaBus_LedDriver *driver = NULL;
    uint8_t channel = 0;
    bool inverted = false;
    int16_t current = -1;       //last written level, -1 = not written yet
public:
    //not connected, all calls do nothing
    MobaBus_LightOutput();
    /**
     * @param pin Arduino pin, dimmable on PWM pins. On the MobaStation (Mega) pins 11-13
     * belong to the DCC signal, use 2, 5, 6, 7, 44, 45, 46 for dimmed lights
     * @param inverted true if the LED is on when the pin is LOW
     */
    MobaBus_LightOutput(uint8_t pin, bool inverted = false);
    //channel 0..15 of a PCA9685 board (dimmable) or pin 0..15 of a MCP23017 (on/off)
    MobaBus_LightOutput(MobaBus_LedDriver &driver, uint8_t channel, bool inverted = false);

    void begin();
    bool connected();
    bool isDimmable();

    void set(bool on);
    //perceived brightness 0..255, outputs without PWM are on from 128
    void setLevel(uint8_t level);
    uint8_t level();
};

//level 0..255 of an effect into the range min..max of the module (brightness CVs)
uint8_t MobaBus_scaleLevel(uint8_t level, uint8_t min, uint8_t max);

//seed random() once from analog noise and the time, used by the light effects
void MobaBus_seedRandom();

#endif
