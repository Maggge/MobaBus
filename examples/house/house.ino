/*
  Lively house: a permanent light and rooms that switch on and off at random times,
  one room is a TV. Switched with accessory (turnout) address 1001: 1 = on, 0 = off.
  Switched on, the rooms come on one after another, switched off they go dark
  spread over 3 minutes and the permanent light goes last.

  Arduino Nano with a MCP2515 CAN module (CS 10, INT 2). PWM pins left with CAN: 3, 5, 6, 9.
  An Arduino pin drives at most 20 mA, use a transistor or a ULN2803 for more LEDs.
*/
#include <Arduino.h>

#include <MobaBus.h>
#include <MobaBus_House.h>

//with EEPROM the house is on again after a restart if it was on before,
//MobaBus mobaBus; works without EEPROM, button and LED
MobaBus mobaBus(0, 8, 9);

MobaBus_CAN can(10, CAN_125KBPS, MCP_8MHZ, 2);

MobaBus_House house(MobaBus_LightOutput(4));    //permanent light: staircase on pin 4

void setup() {
  Serial.begin(115200);

  mobaBus.begin();
  mobaBus.attachInterface(&can);

  house.addRoom(MobaBus_LightOutput(5));            //kitchen
  house.addRoom(MobaBus_LightOutput(6), ROOM_TV);   //living room with TV, needs a PWM pin
  house.addRoom(MobaBus_LightOutput(7));            //bedroom
  house.setRoomTimes(60, 600, 30, 900);             //lit 1-10 min, dark 0.5-15 min
  house.setSwitchTimes(30, 180);                    //on within 30 s, off within 3 min
  house.setAddress(1001);
  mobaBus.attachModule(&house);
}

void loop() {
  mobaBus.loop();
}
