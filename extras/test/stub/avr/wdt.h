#pragma once
#define WDTO_15MS 0
struct Rebooted {};
inline void wdt_enable(int){ throw Rebooted(); }
