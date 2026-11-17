/**
  MobaBus log output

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

#ifndef __MOBABUS_LOG__
#define __MOBABUS_LOG__

#include <Arduino.h>

/*
  Messages of the library (attach, addresses, programming mode) go to Serial.
  On the Nano (ATmega328P) they are off: the texts and the serial driver take about 1 KB
  of flash that the universal sketch needs. Build with -DMOBABUS_LOG=1 to get them there too,
  -DMOBABUS_LOG=0 switches them off everywhere.
*/
#ifndef MOBABUS_LOG
#if defined(__AVR_ATmega328P__)
#define MOBABUS_LOG 0
#else
#define MOBABUS_LOG 1
#endif
#endif

#if MOBABUS_LOG
#define MOBABUS_SERIAL Serial
#else
//swallows the output, the compiler drops the calls and the texts
struct MobaBus_NoLog {
    template<class T> void print(T) const {}
    template<class T> void print(T, int) const {}
    template<class T> void println(T) const {}
    template<class T> void println(T, int) const {}
    void println() const {}
};
static const MobaBus_NoLog mobaBusNoLog;
#define MOBABUS_SERIAL mobaBusNoLog
#endif

#endif
