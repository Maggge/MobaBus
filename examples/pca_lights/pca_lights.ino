/*
  All light effects on one PCA9685 board: 16 dimmable channels over I2C (A4/A5 on the Nano).
  Use a separate board for servos, they need 60 Hz and LEDs would flicker there.

  House 1001 (channels 0-4), candles 1010-1012 (5-7), level crossing 1020 (8, 9).
*/
#include <Arduino.h>

#include <MobaBus.h>
#include <MobaBus_PCA9685.h>
#include <MobaBus_House.h>
#include <MobaBus_Flicker.h>
#include <MobaBus_Blink.h>

MobaBus mobaBus(0, 8, 9);

MobaBus_CAN can(10, CAN_125KBPS, MCP_8MHZ, 2);

MobaBus_PCA9685 lights(0x41);   //address jumper A0 closed, 1 kHz PWM

MobaBus_House house(MobaBus_LightOutput(lights, 0));
MobaBus_Flicker candle1(MobaBus_LightOutput(lights, 5));
MobaBus_Flicker candle2(MobaBus_LightOutput(lights, 6));
MobaBus_Flicker candle3(MobaBus_LightOutput(lights, 7));
MobaBus_Blink crossing(MobaBus_LightOutput(lights, 8), MobaBus_LightOutput(lights, 9));

void setup() {
  Serial.begin(115200);

  mobaBus.begin();
  mobaBus.attachInterface(&can);

  house.addRoom(MobaBus_LightOutput(lights, 1));
  house.addRoom(MobaBus_LightOutput(lights, 2), ROOM_TV);
  house.addRoom(MobaBus_LightOutput(lights, 3));
  house.addRoom(MobaBus_LightOutput(lights, 4));
  house.setAddress(1001);
  mobaBus.attachModule(&house);

  candle1.setAddress(1010);
  candle2.setAddress(1011);
  candle3.setAddress(1012);
  mobaBus.attachModule(&candle1);
  mobaBus.attachModule(&candle2);
  mobaBus.attachModule(&candle3);

  crossing.setFade(120);
  crossing.setAddress(1020);
  mobaBus.attachModule(&crossing);
}

void loop() {
  mobaBus.loop();
}
