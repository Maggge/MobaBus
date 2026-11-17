/*
  16 more pins with a MCP23017 over I2C (Nano: SDA A4, SCL A5, plus 5V and GND).
  The pins A0-A2 of the chip set the address 0x20..0x27, RESET must be tied to 5V.
  Pin 0..7 = GPA0..GPA7, pin 8..15 = GPB0..GPB7.

  - Feedback module 5: occupancy detectors or reed contacts on GPA0-GPA6 and GPB0,
    switching to GND (internal pull-ups). On newer chips GPA7 and GPB7 are outputs only.
  - Lights on GPB1-GPB6 (LED with resistor to GND): street lights 1030 and 1031, a
    flashing light 1032, a house 1033 with a permanent light and 2 rooms (one with TV).
    The chip only switches, no dimming.
*/
#include <Arduino.h>

#include <MobaBus.h>
#include <MobaBus_MCP23017.h>
#include <MobaBus_Blink.h>
#include <MobaBus_House.h>

MobaBus mobaBus(0, 8, 9);

MobaBus_CAN can(10, CAN_125KBPS, MCP_8MHZ, 2);

MobaBus_MCP23017 mcp(0x20);     //A0-A2 to GND

MobaBus_Sensor detectors(mcp, 0, 1, 2, 3, 4, 5, 6, 8, true);

MobaBus_Output street1(MobaBus_LightOutput(mcp, 9));
MobaBus_Output street2(MobaBus_LightOutput(mcp, 10));
MobaBus_Blink beacon(MobaBus_LightOutput(mcp, 11));
MobaBus_House house(MobaBus_LightOutput(mcp, 12));

void setup() {
  Serial.begin(115200);

  mobaBus.begin();
  mobaBus.attachInterface(&can);

  detectors.setAddress(5);
  mobaBus.attachModule(&detectors);

  street1.setAddress(1030);
  street2.setAddress(1031);
  beacon.setAddress(1032);
  mobaBus.attachModule(&street1);
  mobaBus.attachModule(&street2);
  mobaBus.attachModule(&beacon);

  house.addRoom(MobaBus_LightOutput(mcp, 13));
  house.addRoom(MobaBus_LightOutput(mcp, 14), ROOM_TV);
  house.setAddress(1033);
  mobaBus.attachModule(&house);
}

void loop() {
  mobaBus.loop();
}
