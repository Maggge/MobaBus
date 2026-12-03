/**
  MobaBus Servo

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

#ifndef __MOBABUS_SERVO__
#define __MOBABUS_SERVO__

#include "MobaBus.h"
#include "MobaBus_Module.h"

#include <Servo.h>

#include "MobaBus_LightOutput.h"

/**
 * Turnout driven by a servo on an Arduino pin. The position survives a restart
 * (MobaBus with EEPROM), without a saved position the servo starts at angle0.
 */
class MobaBus_Servo : public MobaBus_Module {
private:
    //from a pool shared by all servo modules (servoAcquire): the Servo library never frees the
    //channel of a Servo object, and a universal board builds its modules again with every configuration
    Servo *servo = NULL;
    uint8_t pin;
    MobaBus_LedDriver *driver = NULL;   //PCA9685 instead of a pin
    void attachSignal();
    void writeSignal(uint8_t angle);
    void detachSignal();
    uint8_t angles[2];
    uint8_t actualAngle = 90;
    uint8_t targetAngle = 90;
    bool dir = false;
    bool active = false;
    uint32_t lastMove = 0;
    uint8_t moveSpeed;
    uint16_t autoPowerOff;
    uint32_t idleSince = 0;

public:
    /**
     * Constructor for Servo
     * @param pin of the servo
     * @param angle0 angle of position 0, angle1 of position 1
     * @param speed 0..255, 255 = fastest (one degree per loop)
     * @param autoPowerOff ms after the move until the servo signal is switched off, 0 = never
     */
    MobaBus_Servo(uint8_t pin, uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff);
    /**
     * Servo on a channel of a PCA9685 board, the board must run with 50 Hz
     * (MobaBus_PCA9685(address, 50)), lights on the same board would flicker
     */
    MobaBus_Servo(MobaBus_LedDriver &driver, uint8_t channel, uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff);
    void end() override;

    bool begin();
    void loop();
    void addressed() override;

    void setAngles(uint8_t angle0, uint8_t angle1);
    void setSpeed(uint8_t speed);
    void setAutoPowerOff(uint16_t ms);

    void processPkg(MobaBus_Packet *pkg);

    //CV33 angle0, CV34 angle1, CV35 speed, CV36 autoPowerOff in 10 ms
    uint8_t cvCount() override { return 4; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;

    void setTurnout(bool dir, bool power);
};

#endif
