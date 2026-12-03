/**
  MobaBus FDCAN interface (STM32G0)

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

#ifndef __MOBABUS_FDCAN__
#define __MOBABUS_FDCAN__

#include "MobaBus_Interface.h"

#if MOBABUS_UNIVERSAL_BOARD

/**
 * CAN with the FDCAN1 controller of the STM32G0B1 (PD0 RX, PD1 TX, transceiver TJA1051),
 * classic CAN 2.0B with 29 bit ids, the same packets as MobaBus_CAN with a MCP2515.
 * The registers are written directly, the HAL module of STM32duino is not needed.
 *
 * The controller keeps 3 received messages; receive() is called by every MobaBus::loop().
 * The CAN LED flashes on traffic and blinks while the controller is error passive or bus off
 * (eg. alone on the bus, CAN H/L swapped, other speed). After bus off it starts again by itself.
 */
class MobaBus_FDCAN : public MobaBus_Interface {
private:
    uint32_t bitrate;
    uint8_t ledPin;
    bool started = false;
    bool ledOn = false;
    uint32_t ledAt = 0;             //millis() of the last traffic
    uint32_t lost = 0;
    uint16_t busOffs = 0;
    void led(bool on);
    void service();
public:
    /**
     * @param bitrate the same on all modules and MobaStation (default 125 kbit/s), 10 k .. 1 M
     * @param ledPin LED from +5 V to the pin (open drain), 255 = none
     */
    MobaBus_FDCAN(uint32_t bitrate = 125000, uint8_t ledPin = 255);

    bool begin() override;
    bool Send(MobaDevType type, uint16_t target, uint8_t port, MobaCmd cmd, uint8_t len, uint8_t *data) override;
    bool Receive(MobaBus_Packet &pkg) override;

    //messages lost because the receive FIFO was full
    uint32_t lostMessages();
    //how often the controller went bus off
    uint16_t busOffCount();
    //true while the controller is error passive or bus off
    bool error();
};

#endif
#endif
