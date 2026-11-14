/*
  Candle and fire, both need PWM pins (Nano with CAN: 3, 5, 6, 9).
  Candle: accessory address 1010, fire with a yellow and a red LED: 1011.
  Direction 1 = on, 0 = off.
*/
#include <Arduino.h>

#include <MobaBus.h>
#include <MobaBus_Flicker.h>

MobaBus mobaBus(0, 8, 7);       //EEPROM keeps on/off, status LED on 7 (9 is a PWM pin we need)

MobaBus_CAN can(10, CAN_125KBPS, MCP_8MHZ, 2);

MobaBus_Flicker candle(MobaBus_LightOutput(3), FLICKER_CANDLE);
MobaBus_Flicker fire(MobaBus_LightOutput(5), MobaBus_LightOutput(6), FLICKER_FIRE);

void setup() {
  Serial.begin(115200);

  mobaBus.begin();
  mobaBus.attachInterface(&can);

  candle.setBrightness(180);
  candle.setAddress(1010);
  mobaBus.attachModule(&candle);

  fire.setAddress(1011);
  mobaBus.attachModule(&fire);
}

void loop() {
  mobaBus.loop();
}
