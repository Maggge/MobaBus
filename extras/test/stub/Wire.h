#pragma once
#include <stdint.h>
#include <stddef.h>
//I2C bus with register devices (PCA9685): the first byte of a write sets the register,
//the next ones are written with auto increment. Only addresses in present[] answer.
struct TwoWire { uint32_t clock = 100000; int begins = 0; bool present[128] = {}; uint8_t reg[128][256] = {};
  int tx = -1, ptr = -1; int transmissions = 0;
  void begin(){ begins++; } void setClock(uint32_t c){ clock = c; }
  void beginTransmission(uint8_t a){ tx = a & 0x7F; ptr = -1; }
  size_t write(uint8_t v){ if(tx < 0) return 0; if(ptr < 0) ptr = v; else { reg[tx][ptr] = v; ptr = (ptr + 1) & 0xFF; } return 1; }
  uint8_t endTransmission(){ int a = tx; tx = -1; if(a < 0) return 4; transmissions++; return present[a] ? 0 : 2; }
  //ON and OFF of a PCA9685 channel
  uint16_t on(uint8_t a, uint8_t ch){ return reg[a][6 + 4 * ch] | (reg[a][7 + 4 * ch] << 8); }
  uint16_t off(uint8_t a, uint8_t ch){ return reg[a][8 + 4 * ch] | (reg[a][9 + 4 * ch] << 8); }
  //duty 0..4095 of a channel
  uint16_t duty(uint8_t a, uint8_t ch){ if(on(a, ch) & 0x1000) return 4095; if(off(a, ch) & 0x1000) return 0; return off(a, ch) - on(a, ch); }
};
extern TwoWire Wire;
