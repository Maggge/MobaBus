/**
  MobaBus universal board: IOs and board functions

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

#ifndef __MOBABUS_BOARDIO__
#define __MOBABUS_BOARDIO__

#include "MobaBus_Hardware.h"

#if MOBABUS_UNIVERSAL_BOARD

#include "MobaBus_LightOutput.h"
#include "MobaBus_Standard_IO.h"

/**
 * The 16 IOs of the universal board as a LED driver (channel 0..15 = IO 1..16) and as inputs.
 *
 * - Outputs: the LED goes from +5 V over its resistor to the IO. The pin switches to GND as
 *   open drain, so blue and white LEDs go off fully. Dimmed with 12 bit PWM at 1 kHz; every
 *   IO has a timer channel of its own. Fully on and off are plain GPIO levels.
 * - Inputs: button or contact from the IO to GND, internal pull-up.
 * - Servos use the pin directly (Servo library, TIM7): pin(channel).
 */
class MobaBus_BoardIO : public MobaBus_LedDriver, public MobaBus_InputDriver{
private:
    uint8_t mode[MOBABUS_BOARD_IOS];    //IO_* of each channel
public:
    MobaBus_BoardIO();

    //Arduino pin of IO channel + 1 (for the Servo library and digitalRead)
    static uint32_t pin(uint8_t channel);
    //Arduino pin with the timer of the board (PB15_ALT2, ...), for pinMode() and analogWrite()
    static uint32_t pwmPin(uint8_t channel);

    //the IO is no longer used: input without pull-up, a LED goes off
    void release(uint8_t channel);

    //MobaBus_LedDriver
    void begin() override {}
    void setChannel(uint8_t channel, uint16_t value, bool inverted) override;

    //MobaBus_InputDriver
    void beginInput(uint8_t channel, bool pullUp) override;
    uint16_t readInputs() override;
};

//96 bit unique id of the chip, folded to 32 bits
uint32_t MobaBus_chipId();
//true if the clock runs from the 8 MHz crystal (false: HSI, the crystal did not start)
bool MobaBus_clockFromCrystal();

#endif
#endif
