# MobaBus
MobaBus is an arduino based system to connect turnouts, sensors, lights and other model railroad accessories over can-bus.
You can build custom components with sensors, accessories and others combined on one Arduino, up to 10 modules per Arduino.
The [MobaStation](https://github.com/Maggge/MobaStation) command station drives MobaBus modules with the Z21 app, the multiMAUS
or a control software like Rocrail.

## Modules

| Module | Address | What it does |
|---|---|---|
| `MobaBus_Output` | 1 accessory | digital output, direction 1 = on |
| `MobaBus_Output_2pin` | 1 accessory | turnout with two coils or a bistable relay, switched off again after a time |
| `MobaBus_Servo` | 1 accessory | turnout servo on an Arduino pin, speed and angles adjustable |
| `MobaBus_ServoPCA` | 16 accessories | 16 turnout servos on a PCA9685 board |
| `MobaBus_Sensor` | 1 feedback module | 8 inputs (occupancy detectors, buttons), sent as one R-Bus feedback byte |
| `MobaBus_House` | 1 accessory | lively house: a permanent light and rooms that switch on and off at random, a room can be a TV |
| `MobaBus_Flicker` | 1 accessory | candle or fire, optionally with a second LED (eg. red embers) |
| `MobaBus_Blink` | 1 accessory | flashing light, or two lights flashing alternately (level crossing), optionally fading like a bulb |

Accessories are switched like turnouts: direction 1 (green/straight) = on, 0 = off.
Turnout positions and the on/off state of lights survive a restart when MobaBus uses the EEPROM.

## Addresses

The easiest way is the address in the sketch:

```cpp
MobaBus mobaBus;                        // without EEPROM, button and status LED
MobaBus_Servo turnout(7, 70, 110, 230, 100);

void setup() {
  mobaBus.begin();
  mobaBus.attachInterface(&can);
  turnout.setAddress(1001);             // the sketch wins over the EEPROM
  mobaBus.attachModule(&turnout);
}
```

All settings (angles, speed, times) come from the sketch. The EEPROM keeps addresses, states and settings that were
changed over the bus (see CVs below).

`MobaBus mobaBus(0, MOBABUS_NO_PIN, MOBABUS_NO_PIN)` uses the EEPROM from address 0 without button and status LED,
for boards where every module has a sketch address and every pin is needed (see `examples/nano_module`).

With `MobaBus mobaBus(EEPROMstart, progPin, statusLed)` modules without sketch address can get their address with
a button (to GND) and a status LED. This allows one firmware for many identical boards:

- **Module without address**: the LED blinks (feedback 1 s, accessory 0.5 s). Hold the button 5 s (fast blinking), then
  switch the wanted turnout address in the app (feedback modules: "program R-Bus module"). Modules without address are
  addressed one after another, the others work meanwhile.
- **New address**: hold the button 5 s in normal operation. The LED blinks the number of the offered module
  (3 blinks, pause = module 3). A short press offers the next one, the next switched address is taken, after 30 s
  without command the module keeps its address. Modules with a sketch address are not offered.
- **Reset**: hold the button 10 s. Only the MobaBus part of the EEPROM (`MOBABUS_EEPROM_SIZE` bytes from `EEPROMstart`)
  is erased, the rest belongs to the sketch.

A programming pin that is LOW already at the start is ignored until it was released once. Never use pins 8 and 9 with
the Arduino Motor Shield, these are its brake pins.

## Configuration over the bus (CVs)

Settings can be changed while the layout runs, on the MobaBus page of the MobaStation web interface (ESP firmware),
with "POM accessory" (programming on the main for accessory decoders) of a control software or with
`extras/z21test.py` of MobaStation, eg. `z21test.py 192.168.0.111 cv 1020 33 50`.
MobaStation forwards it to the module with this address (CONFIG_WRITE/CONFIG_READ on the bus). Feedback modules
(`MobaBus_Sensor`) are only reached over the web interface, the Z21 protocol has no CV command for R-Bus modules.

Written values are stored in the EEPROM and win over the sketch until CV8 = 8, they survive a new upload of the sketch.
The EEPROM slot of a module remembers the module type: when the sketch puts another module type into the slot (eg.
modules added or reordered), its old CVs are dropped and the new module starts with the sketch values.

| CV | Meaning |
|---|---|
| 1, 9 | address low/high byte, the new address is used after CV9 was written |
| 7 | MobaBus version (read only) |
| 8 | manufacturer 13 (DIY), write 8 = back to the values of the sketch |
| 30, 31 | type id and number of addresses of the module (read only) |

Module CVs (times in 10 ms or 10 s steps, brightness 0..255):

| Module | CV33 | CV34 | CV35 | CV36 | CV37 | CV38 | CV39 | CV40 |
|---|---|---|---|---|---|---|---|---|
| Servo, ServoPCA | angle 0 | angle 1 | speed | auto off (10 ms) | | | | |
| Sensor | inverted inputs (bit 0 = input 1) | | | | | | | |
| Output | inverted (0/1) | | | | | | | |
| Output_2pin | auto off (10 ms) | inverted (0/1) | | | | | | |
| House | lit min (10 s) | lit max | dark min | dark max | startup | shutdown | brightness max | min (darkest TV scene) |
| Flicker | brightness max | 0 candle, 1 fire | brightness min | | | | | |
| Blink | period (10 ms) | fade (10 ms) | brightness max (on) | min (off phase) | | | | |

The brightness CVs work on dimmable outputs (PWM pin or PCA9685), an output without PWM is simply on.
The effects scale their levels into min..max: a flame never gets darker than min, a bulb with min > 0 glows on.

A changed servo angle is taken at once when the servo stands in this position, so a turnout can be adjusted while
watching it. `MobaBus::discover()` asks all modules for an ANNOUNCE (type, address, type id), the base for a module list.

## Examples

| Example | What it shows |
|---|---|
| `nano_module` | a complete module on a Nano: servo turnout, house with TV, fire, light and 8 sensors, no button needed |
| `servo` | servo turnout with programming button and status LED |
| `servo16x` | 16 servo turnouts on a PCA9685 |
| `standardIO` | outputs, a double coil turnout and 8 sensors |
| `house`, `candle`, `crossing` | the light effects on Nano pins |
| `pca_lights` | all light effects on one PCA9685 |
| `bus_sniffer` | prints every packet on the bus |

## Light effects

```cpp
MobaBus_House house(MobaBus_LightOutput(4));            // permanent light on pin 4
house.addRoom(MobaBus_LightOutput(5));
house.addRoom(MobaBus_LightOutput(6), ROOM_TV);         // TV needs a PWM pin
house.setRoomTimes(60, 600, 30, 900);                   // lit 1-10 min, dark 0.5-15 min
house.setSwitchTimes(30, 180);                          // on within 30 s, off within 3 min

MobaBus_Flicker candle(MobaBus_LightOutput(3));
MobaBus_Flicker fire(MobaBus_LightOutput(5), MobaBus_LightOutput(6), FLICKER_FIRE);
MobaBus_Blink crossing(MobaBus_LightOutput(4), MobaBus_LightOutput(7), 1000);
```

Switched on, the permanent light of a house comes on at once and the rooms one after another. Switched off, the rooms
go dark spread over the shutdown time and the permanent light goes last.

`MobaBus_LightOutput` is an Arduino pin or a channel of a `MobaBus_PCA9685` board. Dimmed effects (candle, fire, TV,
fading) need PWM: on a Nano with CAN module only pins 3, 5, 6 and 9 are left, a PCA9685 adds 16 dimmable channels over
I2C (A4/A5). Use a separate PCA9685 for lights, servos need 60 Hz and LEDs flicker visibly there.

```cpp
MobaBus_PCA9685 lights(0x41);                           // 1 kHz PWM for LEDs
MobaBus_Flicker candle(MobaBus_LightOutput(lights, 5));
```

An Arduino pin drives at most 20 mA, use a transistor or a ULN2803 for more LEDs.

## Modules on the command station

Packets that are sent on a board also reach the modules of this board, and their answers come back with `loop()`.
So MobaStation can drive modules on its own pins without CAN bus, see `examples/MobaStationEffects` of MobaStation.
On the Arduino Mega the pins 11-13 belong to the DCC signal, PWM effects work on 2, 5, 6, 7, 44, 45 and 46.
Three effect modules make the loop of the station about 10 % slower.

## Interfaces

- `MobaBus_CAN(cs, speed, clock, interruptPin)`: MCP2515 module. With the interrupt pin the controller is only read
  when a message waits, 255 = no interrupt pin (polled over SPI). An interface without hardware is not attached.
  The speed must be the same on all modules and on MobaStation (`MOBABUS_CAN_SPEED`, default `CAN_125KBPS`),
  `clock` is the crystal of the module (`MCP_8MHZ` on most cheap boards).
- `MobaBus_UART(stream)`: text lines `#type,address,port,cmd,len,data...`, read without waiting.

## Development

```
make test        # host test on the PC (g++, no board needed)
make examples    # compile all examples for the Arduino Mega
```

Libraries needed:</br>
<a href="https://github.com/coryjfowler/MCP_CAN_lib">MCP_CAN_lib</a></br>
<a href="https://github.com/adafruit/Adafruit-PWM-Servo-Driver-Library">Adafruit-PWM-Servo-Driver-Library</a>
