#pragma once
#include <stdint.h>
#include <vector>
//records the channel values, setPWM (servos) and setPin (LEDs)
struct PwmWrite { uint8_t ch; uint16_t on, off; };
class Adafruit_PWMServoDriver { public:
  uint8_t addr; float freq = 0; int begins = 0; std::vector<PwmWrite> writes; uint16_t pin[16] = {0}; int pinWrites = 0;
  Adafruit_PWMServoDriver(uint8_t a = 0x40): addr(a) {}
  bool begin(){ begins++; return true; } void setPWMFreq(float f){ freq = f; }
  void setPWM(uint8_t ch, uint16_t on, uint16_t off){ writes.push_back({ch, on, off}); }
  void setPin(uint8_t ch, uint16_t v, bool inv){ pin[ch & 15] = inv ? 4095 - v : v; pinWrites++; } };
