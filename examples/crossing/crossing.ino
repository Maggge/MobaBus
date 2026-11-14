/*
  Level crossing with two lights flashing alternately (accessory address 1020)
  and a single warning light that fades like a bulb (address 1021, PWM pin).
  Direction 1 = on, 0 = off.
*/
#include <Arduino.h>

#include <MobaBus.h>
#include <MobaBus_Blink.h>

MobaBus mobaBus;                //addresses from the sketch, no EEPROM, button and LED

MobaBus_CAN can(10, CAN_125KBPS, MCP_8MHZ, 2);

MobaBus_Blink crossing(MobaBus_LightOutput(4), MobaBus_LightOutput(7), 1000);   //1 Hz alternately
MobaBus_Blink warning(MobaBus_LightOutput(3), 1200);

void setup() {
  Serial.begin(115200);

  mobaBus.begin();
  mobaBus.attachInterface(&can);

  crossing.setAddress(1020);
  mobaBus.attachModule(&crossing);

  warning.setFade(150);         //bulb-like
  warning.setAddress(1021);
  mobaBus.attachModule(&warning);
}

void loop() {
  mobaBus.loop();
}
