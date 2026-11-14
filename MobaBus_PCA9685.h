/**
  MobaBus PCA9685 LED driver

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

#ifndef __MOBABUS_PCA9685__
#define __MOBABUS_PCA9685__

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

#include "MobaBus_LightOutput.h"

/**
 * PCA9685 board for lights: 16 dimmable channels over I2C (A4/A5 on the Nano,
 * 20/21 on the Mega). Several MobaBus_LightOutput share one object.
 * Not for servos on the same board: servos need 50-60 Hz, LEDs flicker visibly there.
 */
class MobaBus_PCA9685 : public MobaBus_LedDriver{
private:
    Adafruit_PWMServoDriver driver;
    uint16_t frequency;
    bool started = false;
public:
    /**
     * @param i2cAddress 0x40 .. 0x7F, set with the solder jumpers of the board
     * @param frequency PWM frequency for the LEDs (24..1526 Hz)
     */
    MobaBus_PCA9685(uint8_t i2cAddress = 0x40, uint16_t frequency = 1000);

    //called by the outputs, only the first call initializes the board
    void begin() override;
    //value 0..4095
    void setChannel(uint8_t channel, uint16_t value, bool inverted) override;
};

#endif
