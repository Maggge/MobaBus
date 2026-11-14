#pragma once
#include <stdint.h>
#include <string.h>
struct EEPROMClass { uint8_t mem[4096]; int writes = 0;
  uint8_t read(int a){ return mem[a & 4095]; }
  void update(int a, uint8_t v){ if(a < 0 || a > 4095) outOfRange++; if(mem[a & 4095] != v){ mem[a & 4095] = v; writes++; } }
  template<class T> void get(int a, T &t){ memcpy(&t, &mem[a], sizeof(T)); }
  template<class T> void put(int a, const T &t){ for(size_t i = 0; i < sizeof(T); i++) update(a + i, ((const uint8_t*)&t)[i]); }
  uint16_t length(){ return 4096; } int outOfRange = 0; };
extern EEPROMClass EEPROM;
