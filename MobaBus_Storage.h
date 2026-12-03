/**
  MobaBus storage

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

#ifndef __MOBABUS_STORAGE__
#define __MOBABUS_STORAGE__

#include "MobaBus_Hardware.h"

/*
  MOBABUS_STORAGE is the EEPROM of the library: the internal one of the Arduino (EEPROM.h),
  on the universal board the AT24C64D (MobaBus_I2CEEPROM). Both have read(), update(),
  write(), get(), put() and length().
  MobaBus_storageLoop() writes changed bytes in the background (called by MobaBus::loop()),
  MobaBus_storageFlush() writes all of them now (before a reset).
*/
#if MOBABUS_UNIVERSAL_BOARD
#include "MobaBus_I2CEEPROM.h"
#define MOBABUS_STORAGE mobaBusEEPROM
inline void MobaBus_storageLoop(){ mobaBusEEPROM.loop(); }
inline void MobaBus_storageFlush(){ mobaBusEEPROM.flush(); }
#else
#include <EEPROM.h>
#define MOBABUS_STORAGE EEPROM
inline void MobaBus_storageLoop(){}
inline void MobaBus_storageFlush(){}
#endif

#endif
