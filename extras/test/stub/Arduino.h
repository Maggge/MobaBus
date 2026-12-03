#pragma once
//Arduino replacement for the host test: time (fakeMillis), pins, PWM and random are simulated
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <string>
#include <deque>
#include <random>
typedef uint8_t byte; typedef bool boolean;
class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))
#define PROGMEM
#define pgm_read_byte(p) (*(const uint8_t *)(p))
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define FALLING 2
#define A0 54
#define NOT_AN_INTERRUPT -1
extern uint32_t fakeMillis;
inline uint32_t millis(){ return fakeMillis; }
inline uint32_t micros(){ return fakeMillis * 1000; }
inline void delay(unsigned long ms){ fakeMillis += ms; }
inline void delayMicroseconds(unsigned int){}
inline void noInterrupts(){}
inline void interrupts(){}
extern int pinLevel[100]; extern int pinWrites[100]; extern int pinPwm[100]; extern int pwmWrites[100];
extern int badPin;   //access to a pin that does not exist (eg. MOBABUS_NO_PIN)
inline bool pinOk(int p){ if(p < 0 || p >= 100){ badPin++; return false; } return true; }
inline int digitalRead(int p){ return pinOk(p) ? pinLevel[p] : 0; }
inline void digitalWrite(int p, int v){ if(pinOk(p)){ pinLevel[p] = v; pinWrites[p]++; } }
inline void analogWrite(int p, int v){ pinPwm[p] = v; pwmWrites[p]++; pinLevel[p] = v > 127; }
//noise in the lowest bits like a real ADC: boards that make a new id at the same moment differ
inline int analogRead(int){ static unsigned n = 0; return 512 + (++n * 7919 % 5) - 2; }
inline void pinMode(int p, int){ pinOk(p); }
inline bool digitalPinHasPWM(int p){ return p == 3 || p == 5 || p == 6 || p == 9 || p == 10 || p == 11 || p == 44 || p == 45 || p == 46; }
inline int digitalPinToInterrupt(int p){ return p == 2 ? 0 : p == 3 ? 1 : NOT_AN_INTERRUPT; }
inline void attachInterrupt(int, void (*)(void), int){}
inline long map(long x, long a, long b, long c, long d){ return (x - a) * (d - c) / (b - a) + c; }
extern std::mt19937 rng;
inline void randomSeed(unsigned long){}       //the test keeps its fixed seed
inline long random(long howbig){ return howbig <= 0 ? 0 : (long)(rng() % (unsigned long)howbig); }
inline long random(long lo, long hi){ return lo >= hi ? lo : lo + random(hi - lo); }
class String { public: std::string s; String(const char *c = ""): s(c){} String(const std::string &x): s(x){}
  friend String operator+(const char *a, const String &b){ return String(std::string(a) + b.s); }
  String operator+(const char *b) const { return String(s + b); } };
class Stream { public: std::string out; std::deque<int> in;
  void push(const std::string &x){ for(unsigned char c: x) in.push_back(c); }
  int available(){ return in.size(); }
  int read(){ if(in.empty()) return -1; int c = in.front(); in.pop_front(); return c; }
  void print(const char *x){ out += x; } void print(const __FlashStringHelper *x){ out += (const char*)x; }
  void print(const String &x){ out += x.s; } void print(char c){ out += c; } void print(int x){ out += std::to_string(x); }
  void print(unsigned x){ out += std::to_string(x); } void print(long x){ out += std::to_string(x); }
  template<class T> void println(T x){ print(x); out += "\n"; } void println(){ out += "\n"; } };
typedef Stream SerialStub;
extern SerialStub Serial;
