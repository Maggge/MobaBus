/**
  MobaBus Servo PCA9685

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

#ifndef __MOBA_SERVO_PCA__
#define __MOBA_SERVO_PCA__

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

#include "MobaBus.h"
#include "MobaBus_Module.h"

#define SERVOMIN  100 // this is the 'minimum' pulse length count (out of 4096)
#define SERVOMAX  550 // this is the 'maximum' pulse length count (out of 4096)575

#define PCA_SERVOS 16

/**
 * 16 turnout servos on one PCA9685 board, 16 consecutive addresses from the module address.
 * The positions survive a restart (MobaBus with EEPROM). The board runs at 60 Hz for the
 * servos, LEDs on the same board would flicker: use a second board for lights.
 */
class MobaBus_ServoPCA : public MobaBus_Module {
private:
    Adafruit_PWMServoDriver servoBoard;
    uint8_t angles[PCA_SERVOS][2];
    uint8_t actualAngle[PCA_SERVOS];
    uint8_t targetAngle[PCA_SERVOS];
    bool active[PCA_SERVOS];
    int16_t remainingTime[PCA_SERVOS];
    uint16_t positions = 0;         //bit n = position of servo n
    uint8_t startChannel = 0;       //servos are switched on one after another
    uint32_t lastStart = 0;
    uint32_t lastMove = 0;
    uint8_t moveSpeed;
    uint16_t autoPowerOff;
    void writeAngle(uint8_t ch, uint8_t angle);

public:
    /**
     * Constructor for Turnouts with one PCA9685 module
     * initialized with standard Address 0x40
     */
    MobaBus_ServoPCA(uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff);

    /**
     * Constructor for Turnouts with one or multiple PCA9685 modules
     * @param addr of the module (standard = 0x40)
     */
    MobaBus_ServoPCA(uint16_t addr, uint8_t angle0, uint8_t angle1, uint8_t speed, uint16_t autoPowerOff);

    bool begin();
    void loop();
    void addressed() override;

    //angles of one servo, the constructor sets them for all
    void setAngles(uint8_t channel, uint8_t angle0, uint8_t angle1);

    void processPkg(MobaBus_Packet *pkg);

    //for all 16 servos: CV33 angle0, CV34 angle1, CV35 speed, CV36 autoPowerOff in 10 ms
    uint8_t cvCount() override { return 4; }
    bool getCV(uint8_t index, uint8_t &value) override;
    bool setCV(uint8_t index, uint8_t value) override;

    void setTurnout(uint8_t pin, uint8_t dir, bool power = true);
};

#endif
