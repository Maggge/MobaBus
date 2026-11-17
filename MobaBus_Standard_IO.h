/**
  MobaBus Standard Inputs/Outputs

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

#ifndef __MOBABUS_STANDARD_IO__
#define __MOBABUS_STANDARD_IO__

#include "MobaBus_Module.h"
#include "MobaBus.h"
#include "MobaBus_LightOutput.h"

/**
 * Chip with digital inputs, eg. MobaBus_MCP23017. MobaBus_Sensor only uses this interface,
 * so the code of a driver is only linked into sketches that create one.
 */
class MobaBus_InputDriver{
public:
    virtual void beginInput(uint8_t pin, bool pullUp) = 0;
    //all inputs, bit n = pin n
    virtual uint16_t readInputs() = 0;
};

/**
 * 8 inputs = one feedback module (R-Bus), the state of all 8 is sent as one byte
 */
class MobaBus_Sensor : public MobaBus_Module{
private:
    uint8_t pin[8];
    MobaBus_InputDriver *inputs = NULL;
    bool pullUp;
    uint8_t invertMask = 0;
    bool state[8] = {0,0,0,0,0,0,0,0};
    uint32_t lastChange[8] = {0,0,0,0,0,0,0,0};
    void sendStates();
    bool readPin(uint8_t i);
    bool used(uint8_t i);
public:
    /**
     * Constructor
     * @param pinX number, 0 or MOBABUS_NO_PIN if not used. A6/A7 of the Nano work too
     * (analog inputs only, they have no pull-up: use an external resistor)
     * @param pullup if true pinMode is INPUT_PULLUP else INPUT
     */
    MobaBus_Sensor(uint8_t pin1, uint8_t pin2, uint8_t pin3, uint8_t pin4, uint8_t pin5, uint8_t pin6, uint8_t pin7, uint8_t pin8, bool pullup);
    /**
     * Inputs on a chip, eg. pins 0..15 of a MobaBus_MCP23017
     * @param pinX pin of the chip, MOBABUS_NO_PIN if not used (0 is a pin here)
     */
    MobaBus_Sensor(MobaBus_InputDriver &driver, uint8_t pin1, uint8_t pin2, uint8_t pin3, uint8_t pin4, uint8_t pin5, uint8_t pin6, uint8_t pin7, uint8_t pin8, bool pullup);

    //bit i = input i+1 reports the opposite (eg. a light barrier that is LOW while free)
    void setInverted(uint8_t mask);

    bool begin();
    void loop();
    void addressed() override;
    void processPkg(MobaBus_Packet *pkg);

    //CV33 inverted inputs, bit 0 = input 1 ... bit 7 = input 8
    uint8_t cvCount() override { return 1; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;
};

/**
 * One digital output, direction 1 = on. The state survives a restart (MobaBus with EEPROM).
 */
class MobaBus_Output : public MobaBus_Module{
private:
    MobaBus_LightOutput out;
    bool inverted;
    bool state = false;
    bool started = false;
    void write();
public:
    MobaBus_Output(uint8_t pin, bool inverted);
    //on a channel of a PCA9685 board (fully on/off) or a pin
    MobaBus_Output(MobaBus_LightOutput out, bool inverted = false);
    void end() override;

    bool begin();
    void loop();
    void addressed() override;
    void processPkg(MobaBus_Packet *pkg);
    void setTurnout(bool dir);

    //CV33 inverted (1 = the pin is LOW while on)
    uint8_t cvCount() override { return 1; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;
};

/**
 * Turnout with two coils or a bistable relay: one pin per direction,
 * switched off again after autoPowerOff ms (0 = stays on)
 */
class MobaBus_Output_2pin : public MobaBus_Module{
private:
     uint8_t pin[2];
     bool inverted;
     bool state = false;
     bool active = false;
     uint32_t powerOnAt = 0;
     uint16_t autoPowerOff;
     bool started = false;
public:
    MobaBus_Output_2pin(uint8_t pin1, uint8_t pin2, bool inverted, uint16_t autoPowerOff);

    bool begin();
    void loop();
    void addressed() override;
    void processPkg(MobaBus_Packet *pkg);
    void setTurnout(bool dir, bool power);

    //CV33 autoPowerOff in 10 ms (0 = stays on), CV34 inverted (1 = the pins are LOW while on)
    uint8_t cvCount() override { return 2; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;
};

#endif
