/**
  MobaBus MCP23017 I/O expander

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

#ifndef __MOBABUS_MCP23017__
#define __MOBABUS_MCP23017__

#include <Arduino.h>
#include <Wire.h>

#include "MobaBus_LightOutput.h"
#include "MobaBus_Standard_IO.h"

/**
 * MCP23017: 16 digital pins over I2C (A4/A5 on the Nano, 20/21 on the Mega), address 0x20..0x27
 * with the pins A0-A2 of the chip. Pin 0..7 = GPA0..GPA7, pin 8..15 = GPB0..GPB7.
 *
 * - Outputs: MobaBus_LightOutput(mcp, pin) for MobaBus_Output, Blink, House, Flicker, ...
 *   They switch on/off only, the chip has no PWM. A pin becomes an output on its first use.
 * - Inputs: MobaBus_Sensor(mcp, pin1, ..., pin8, pullup) = one feedback module.
 *   All 16 pins are read with one I2C access, several sensors share it.
 * - Directly: pinMode(), digitalWrite(), digitalRead() like on the Arduino.
 *
 * Note: on chips made since 2020 GPA7 and GPB7 (pin 7 and 15) are outputs only (Microchip
 * datasheet, revision C). Use them for lights, not for inputs.
 * The registers are written directly with Wire, no other library is needed.
 */
class MobaBus_MCP23017 : public MobaBus_LedDriver, public MobaBus_InputDriver{
private:
    uint8_t i2cAddress;
    uint16_t dir = 0xFFFF;      //IODIR: 1 = input (power on state of the chip)
    uint16_t pullUps = 0;       //GPPU
    uint16_t latch = 0;         //OLAT: levels of the outputs
    uint16_t inputs = 0;        //last read GPIO
    uint32_t readAt = 0;
    bool haveInputs = false;
    bool started = false;
    void write16(uint8_t reg, uint16_t value);
    bool read16(uint8_t reg, uint16_t &value);
public:
    //@param i2cAddress 0x20 .. 0x27
    MobaBus_MCP23017(uint8_t i2cAddress = 0x20);

    //called by outputs and sensors, only the first call initializes the chip
    void begin() override;
    //true if the chip answers on the I2C bus
    bool present();
    //all pins inputs without pull-up, outputs low (the power on state)
    void reset();

    //INPUT, INPUT_PULLUP or OUTPUT, pin 0..15
    void pinMode(uint8_t pin, uint8_t mode);
    void digitalWrite(uint8_t pin, bool level);
    //reads the chip, true = HIGH
    bool digitalRead(uint8_t pin);
    //all 16 pins from the chip, bit n = pin n
    uint16_t readAll();

    //MobaBus_LedDriver: on from half the value, no dimming
    void setChannel(uint8_t channel, uint16_t value, bool inverted) override;
    bool dimmable() override { return false; }

    //MobaBus_InputDriver
    void beginInput(uint8_t pin, bool pullUp) override;
    //read at most every 2 ms, the sensors on the chip share one I2C access
    uint16_t readInputs() override;
};

#endif
