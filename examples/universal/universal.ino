/*
  Universal module: one sketch for every board. What hangs on which pin is configured on the
  MobaBus page of the MobaStation web interface ("Konfigurieren") and kept in the EEPROM,
  also the addresses. Something added later only has to be entered there.

  Arduino Nano with a MCP2515 CAN module:
    D2, D10-D13   CAN module (INT, CS, SPI)
    A4, A5        I2C for up to two PCA9685 boards (0x40, 0x41), 16 channels each,
                  a board runs either for lights (1 kHz) or for servos (50 Hz)
    D3-D9, A0-A3  free IOs: outputs, inputs, servos (PWM for LEDs and candles: D3, D5, D6, D9)
    A6, A7        inputs only (no pull-up, use an external resistor)

  Functions: digital output, dimmable LED, candle, fire (1 or 2 LEDs), flashing light,
  alternating flasher (level crossing), house with rooms and TV, servo, sensors
  (feedback module with up to 8 inputs).

  MobaBus universal board (hardware/universal, STM32G0B1): IO 1-16 on the headers, all with
  PWM (LEDs from +5 V to the IO), input and servo; PCA9685/MCP23017 at the expansion connector.
  Board "Generic STM32G0B1CBTx" with USB CDC, see "make universal-board" in the Makefile.

  The CAN speed must be the same on all modules and MobaStation (default 125 kbit/s).
*/
#include <Arduino.h>

#include <MobaBus.h>
#include <MobaBus_Universal.h>

//EEPROM from address 0, no programming button and no status LED (the addressing code with
//the button is not linked)
MobaBus mobaBus(0);

#if MOBABUS_UNIVERSAL_BOARD
MobaBus_FDCAN can(125000, MOBABUS_PIN_LED_CAN);
#else
MobaBus_CAN can(10, CAN_125KBPS, MCP_8MHZ, 2);
#endif

MobaBus_Universal board(mobaBus);

void setup() {
#if MOBABUS_UNIVERSAL_BOARD
  //log over USB (serial monitor), the board does not wait for it
  Serial.begin(115200);
#endif
  mobaBus.begin();
  mobaBus.attachInterface(&can);
  board.begin();
}

void loop() {
  mobaBus.loop();
}
