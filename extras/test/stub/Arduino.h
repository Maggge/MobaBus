#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <string>
typedef uint8_t byte; typedef bool boolean;
class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define A0 54
extern uint32_t fakeMillis;
inline uint32_t millis(){ return fakeMillis; }
inline void delay(unsigned long ms){ fakeMillis += ms; }
extern int pinLevel[100]; extern int pinWrites[100];
inline int digitalRead(int p){ return pinLevel[p]; }
inline void digitalWrite(int p, int v){ pinLevel[p] = v; pinWrites[p]++; }
inline void pinMode(int, int){}
class String { public: std::string s; String(const char *c = ""): s(c){} String(const std::string &x): s(x){}
  friend String operator+(const char *a, const String &b){ return String(std::string(a) + b.s); }
  String operator+(const char *b) const { return String(s + b); } };
struct SerialStub { std::string out;
  void print(const char *x){ out += x; } void print(const __FlashStringHelper *x){ out += (const char*)x; }
  void print(const String &x){ out += x.s; } void print(int x){ out += std::to_string(x); }
  template<class T> void println(T x){ print(x); out += "\n"; } void println(){ out += "\n"; } };
extern SerialStub Serial;
