#pragma once
#include <stdint.h>
struct TwoWire { uint32_t clock = 100000; void begin(){} void setClock(uint32_t c){ clock = c; } };
extern TwoWire Wire;
