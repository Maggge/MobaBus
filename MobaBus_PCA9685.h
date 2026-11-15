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

#include "MobaBus_LightOutput.h"

/**
 * PCA9685 board: 16 PWM channels over I2C (A4/A5 on the Nano, 20/21 on the Mega).
 * Several MobaBus_LightOutput share one object. The board has one frequency for all
 * channels: lights need ~1 kHz (they flicker visibly at servo frequencies), servos 50 Hz.
 * The registers are written directly, without the Adafruit library and its float math
 * (about 2 KB less flash on a Nano).
 */
class MobaBus_PCA9685 : public MobaBus_LedDriver{
private:
    uint8_t i2cAddress;
    uint16_t frequency;
    uint8_t prescale = 0;
    bool started = false;
    void writeReg(uint8_t reg, uint8_t value);
    void writeChannel(uint8_t channel, uint16_t on, uint16_t off);
public:
    /**
     * @param i2cAddress 0x40 .. 0x7F, set with the solder jumpers of the board
     * @param frequency PWM frequency, 24..1526 Hz (1000 for lights, 50 for servos)
     */
    MobaBus_PCA9685(uint8_t i2cAddress = 0x40, uint16_t frequency = 1000);

    //called by the outputs, only the first call initializes the board
    void begin() override;
    //value 0..4095
    void setChannel(uint8_t channel, uint16_t value, bool inverted) override;
    //servo pulse in microseconds, 0 = no signal
    void setPulseUs(uint8_t channel, uint16_t us) override;
    //new frequency, the board is initialized again at the next begin()
    void setFrequency(uint16_t frequency);
    uint16_t getFrequency();
    //all channels off
    void allOff();
    //true if the board answers on the I2C bus
    bool present();
};

#endif
