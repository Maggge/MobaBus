/*
  A complete module on an Arduino Nano: servo turnout, lively house, fire, a simple light
  and 8 occupancy sensors, every pin of the Nano is used.

  Pins
    D2, D10-D13   MCP2515 CAN module (INT, CS, SPI)
    D9            servo turnout                     accessory address 1001
    D3, D5        house: room and room with TV      accessory address 1002
    D6            fire                              accessory address 1003
    D4            simple light on/off               accessory address 1004
    A0-A5, D7, D8 sensors to GND (internal pull-up) feedback module 1 (R-Bus inputs 1-8)

  The addresses come from the sketch, so the module needs no button and no status LED.
  The EEPROM keeps the turnout position, the light states and the settings changed over
  the bus (CVs, eg. the servo angles on the MobaBus page of the MobaStation web interface).

  MobaStation: the turnout mode must be "combined" with DCC turnouts up to 1000 (or
  "MobaBus only"), otherwise the commands for 1001-1004 go to the DCC track only.
  The CAN speed must be the same on all modules and the command station (MOBABUS_CAN_SPEED of
  MobaStation, default 125 kbit/s), most MCP2515 modules have an 8 MHz crystal.

  Power: the servo needs its own 5 V supply (common GND with the Nano), an Arduino pin
  drives at most 20 mA, use a transistor or a ULN2803 for more LEDs.
*/
#include <Arduino.h>

#include <MobaBus.h>
#include <MobaBus_Servo.h>
#include <MobaBus_House.h>
#include <MobaBus_Flicker.h>
#include <MobaBus_Standard_IO.h>

//EEPROM from address 0, no programming button and no status LED (the addressing code with
//the button is not linked)
MobaBus mobaBus(0);

MobaBus_CAN can(10, CAN_125KBPS, MCP_8MHZ, 2);

//angle 70/110, speed 235 = 20 ms per degree, signal off 500 ms after the move (no buzzing)
MobaBus_Servo turnout(9, 70, 110, 235, 500);
MobaBus_House house;
MobaBus_Flicker fire(MobaBus_LightOutput(6), FLICKER_FIRE);
MobaBus_Output light(4, false);
MobaBus_Sensor sensors(A0, A1, A2, A3, A4, A5, 7, 8, true);

void setup() {
  Serial.begin(115200);

  mobaBus.begin();
  mobaBus.attachInterface(&can);

  turnout.setAddress(1001);
  mobaBus.attachModule(&turnout);

  house.addRoom(MobaBus_LightOutput(3));            //room
  house.addRoom(MobaBus_LightOutput(5), ROOM_TV);   //living room with TV
  house.setRoomTimes(60, 600, 30, 900);             //lit 1-10 min, dark 0.5-15 min
  house.setSwitchTimes(20, 120);                    //on within 20 s, off within 2 min
  house.setAddress(1002);
  mobaBus.attachModule(&house);

  fire.setAddress(1003);
  mobaBus.attachModule(&fire);

  light.setAddress(1004);
  mobaBus.attachModule(&light);

  sensors.setAddress(1);
  mobaBus.attachModule(&sensors);
}

void loop() {
  mobaBus.loop();
}
