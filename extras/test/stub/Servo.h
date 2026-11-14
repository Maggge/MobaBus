#pragma once
#include <vector>
//records what the module does with the servo
class Servo { public: int pin = -1; bool attachedFlag = false; std::vector<int> writes;
  uint8_t attach(int p){ pin = p; attachedFlag = true; return 1; } void detach(){ attachedFlag = false; }
  void write(int a){ writes.push_back(a); } bool attached(){ return attachedFlag; } };
