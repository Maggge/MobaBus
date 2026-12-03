# MobaBus universal module

Own board for the MobaBus universal sketch:

- STM32G0B1CBT6 (64 MHz, 128 KB flash, 144 KB RAM);
- CAN with FDCAN1 and a TJA1051T/3;
- 16 IOs on 3-pin headers;
- an I2C expansion connector at 5 V;
- an EEPROM AT24C64D (24C64);
- USB-C for flashing (DFU) and debug output.

Status: **board 0.1 ordered** (first batch, STM32G0B1CBT6), fabrication files in `fab/`. Test and the fit check with the housing are still open. Changes for later variants: see [Next variant](#next-variant).

The SMD parts are assembled by JLCPCB, the through hole parts are soldered by hand.

## Files

| File | Content |
|---|---|
| `gen_schematic.py` | Generates `universal.kicad_sch` with `../tools/kicadgen.py`. Change parts and nets here, then run it again. |
| `universal.kicad_sch` | Generated schematic, open in KiCad 10. |
| `place_pcb.py` | Generates `universal.kicad_pcb` from the netlist: outline 80 x 60 mm, footprints, nets, placement, GND planes, net classes. Overwrites the board, so use it only before routing. |
| `route_pcb.py` | `prepare`: hand routes of the power block, GND vias at the SMD pads, `universal.dsn` for Freerouting. `import`: reads `universal.ses`, adds stitching vias, fills the GND planes, cleans up. |
| `build_pcb.sh` | Runs everything: schematic, ERC, net check, placement, several Freerouting runs in parallel with different costs, DRC; keeps the best board. |
| `universal.kicad_dru` | DRC rules: the courtyards and outlines of the IO header field may overlap. |
| `expected_nets.json` | Nets as the generator meant them, used by `../tools/check_nets.py`. |

```sh
python3 gen_schematic.py
K="flatpak run --command=kicad-cli org.kicad.KiCad"
$K sch erc --severity-all -o erc.rpt universal.kicad_sch
$K sch export netlist -o universal.net universal.kicad_sch
python3 ../tools/check_nets.py
```

The board is made by a script, which overwrites `universal.kicad_pcb`:

```sh
FREEROUTING_JAR=~/Downloads/freerouting-2.5.0.jar ./build_pcb.sh 12
```

It needs Java and [Freerouting](https://github.com/freerouting/freerouting) 2.5.0. Freerouting gives the same result for the same input, so the runs differ in their via and ripup costs.

To change something by hand in KiCad, do it after the last run of the script.

## Board

80 x 60 mm, 2 layers, 4 M3 holes in the corners. Parts stay 3 mm away from the edge (housing wall), except the edge connectors.

- **Top edge**: supply terminal and the two bus terminals (openings outwards).
- **Top right**: the Ident button (13 mm high, for a plunger through the lid), the LEDs Status, CAN and Power in a row, and the reset button.
- **Left edge**: USB-C.
- **Right edge**: the expansion socket.
- **Bottom**: the IO field, 3 x 16 pins at 2.54 mm. H5 and H6 left and right of it hold an optional screw terminal board that plugs onto the pins.
- **Net classes**:
  - Default: 0.25 mm track, 0.15 mm clearance.
  - Power: 0.8 mm for VIN_RAW, VIN_F, VSUP, U1_SW, +5V and GND.
  - Freerouting narrows tracks to 0.19 mm at the fine pitch pads (JLCPCB allows 0.1 mm).
- **Routing**:
  - Laid by hand (`route_pcb.py`): the power block. Input path, the hot loop C2/C4 straight to VIN/GND of the LMR33630, the SW node to L1, the boot capacitor and the output capacitors.
  - Laid by Freerouting: everything else.
  - Both layers carry GND planes, joined by stitching vias.

## IOs

Each IO has a 3-pin header: signal, +5 V, GND (servo order), with 100 Ω in the signal line.

- **Servos** plug in directly. The 3.3 V signal is enough for common servos.
- **LEDs** go from +5 V to the IO, with a series resistor. The pin switches to GND as open drain, also with PWM. This way blue and white LEDs work too.
- **Buttons and feedback contacts** go from the IO to GND, with the internal pull-up.
- All IO pins are 5 V tolerant as digital pins (FT in the datasheet). PA4/PA5 are only 3.6 V tolerant and are not used.

Each IO has a timer channel of its own, so PWM works on all 16 at once:

| IO | Pin | PWM | STM32duino pin for `analogWrite` | ADC |
|---|---|---|---|---|
| 1 | PA0 | TIM2_CH1 | `PA0` | yes |
| 2 | PA1 | TIM2_CH2 | `PA1` | yes |
| 3 | PA2 | TIM2_CH3 | `PA2` | yes |
| 4 | PA3 | TIM2_CH4 | `PA3` | yes |
| 5 | PB15 | TIM15_CH2 | `PB15_ALT2` | |
| 6 | PA6 | TIM16_CH1 | `PA6_ALT1` | yes |
| 7 | PA7 | TIM17_CH1 | `PA7_ALT3` | yes |
| 8 | PB0 | TIM3_CH3 | `PB0_ALT1` | yes |
| 9 | PB1 | TIM3_CH4 | `PB1_ALT1` | yes |
| 10 | PB3 | TIM1_CH2 | `PB3` | |
| 11 | PB4 | TIM3_CH1 | `PB4` | |
| 12 | PB5 | TIM3_CH2 | `PB5` | |
| 13 | PB8 | TIM4_CH3 | `PB8` | |
| 14 | PB9 | TIM4_CH4 | `PB9` | |
| 15 | PB13 | TIM1_CH1N | `PB13` | |
| 16 | PB14 | TIM15_CH1 | `PB14_ALT1` | |

The servo library of STM32duino uses TIM7 and works on any pin.

## Other pins

| Pin | Use |
|---|---|
| PD0, PD1 | FDCAN1 RX, TX |
| PB6, PB7 | I2C1 SCL, SDA, through the PCA9306 to the expansion connector (5 V) |
| PB10, PB11 | I2C2 SCL, SDA, EEPROM AT24C64D at 0x50 |
| PB12 | INT of the expansion connector (open drain, common for all expansions) |
| PB2 | reserve pin of the expansion connector |
| PC13 | Ident button (to GND, internal pull-up) |
| PC6, PC7 | Status LED, CAN LED (from +5 V, pin as open drain) |
| PA11, PA12 | USB D-, D+ |
| PA13, PA14 | SWDIO, SWCLK (PA14 is BOOT0 too) |
| PA9, PA10 | USART1 TX, RX, debug pads |
| PF0, PF1 | 8 MHz crystal (HSE) |
| PA4, PA5, PA8, PA15, PD2, PD3, PC14, PC15 | not used. PA4/PA5 are only 3.6 V tolerant. PD2/PD3 are USB-C PD pins and drive only 1-2 mA. |

## Fabrication (JLCPCB)

```sh
flatpak run --command=kicad-cli org.kicad.KiCad sch export netlist -o universal.net universal.kicad_sch
python3 make_fab.py [BOARDS]     # default 5 boards
```

`make_fab.py` reads the netlist (fields LCSC, Manufacturer, MPN) and the board.

| File | Use |
|---|---|
| `fab/universal-gerber.zip` | PCB order: 2 layers, 80 x 60 mm, 1.6 mm |
| `fab/universal-bom.csv` | assembly BOM: Comment, Designator, Footprint, LCSC Part # |
| `fab/universal-cpl.csv` | assembly placement (top side) |
| `fab/universal-hand.csv` | order list for the parts soldered by hand (terminals and their plugs, pin header strips, socket, jumper, Ident button), quantities for BOARDS boards, with manufacturer part numbers (Mouser BOM tool) and LCSC numbers |
| `fab/universal-hand-lcsc.csv` | the same for the LCSC BOM tool: LCSC Part Number, Quantity, Designator, Comment |

- The LCSC numbers are set in `gen_schematic.py` (table `LCSC`). Parts without a number are soldered by hand; their part numbers are in table `HAND` (schematic) and in `EXTRAS` and `HAND_LCSC` (`make_fab.py`).
- At LCSC the Phoenix terminals and plugs are the same parts. Socket J7, the Ident button, the pin header strip and the jumper are equivalent parts of other makers.
- The IO headers J10-J25 and JP1 are cut from two 1x40 pin header strips. J4 (SWD) and J5 (UART) are solder pads only.
- `make_fab.py` corrects the rotations of the JLCPCB part models (`ROTATION` by footprint, `ROTATION_PART` by LCSC number) and the position of the USB-C socket (`OFFSET`). Checked in the placement preview on 2026-11-23. After a change check it again, mainly:
  - pin 1 of U1-U7, Q1, D6 and Y1;
  - the polarity of C1, D2-D8;
  - the contacts of the USB-C socket J6 on their pads.
- Hand soldered parts, other sources:
  - Ident button SW1: Diptronics DTS-66N (THT, 6 x 6 mm, 13 mm high), also at reichelt. SMD versions (DTSM-66K, Wurth 4301821...) do not fit.
  - Expansion socket J7: W+P 154-010-2-50-00 at reichelt fits the holes. It takes 0.635 mm square pins; its opening sits about 2.3 mm behind the board edge instead of 0.6 mm.
- The parts chosen for availability at JLCPCB:
  - AO3407A as reverse polarity MOSFET;
  - Sunlord SWPA8040S 6.8 uH as inductor;
  - PTC 1812 2 A / 33 V (the board takes at most about 1.5 A at 12 V);
  - NUP2105L as CAN protection;
  - XKB TS-1187A as reset and boot buttons.

## Housing

3D printed, base, lid and blind cover, made in SolidCraft 0.47 (`gehaeuse/`):

| File | Content |
|---|---|
| `gehaeuse/gehaeuse.sc` | SolidCraft design (the print faces are not saved in it: set them again with body.print_face before an export) with the board (STEP from KiCad) for the fit check; the sizes are parameters (`wall`, `gap`, `floor_t`, `standoff`, `lid_t`, `inner_h`, ...) |
| `gehaeuse/unterteil.stl`, `gehaeuse/deckel.stl`, `gehaeuse/blende.stl` | print files, already in print orientation |
| `gehaeuse/gehaeuse.3mf` | all three parts in one file (in the slicer: Arrange, they lie at the origin) |
| `gehaeuse/gehaeuse.step` | the three parts for other CAD programs |
| `gehaeuse/universal-board.step` | the board with its parts, `kicad-cli pcb export step --subst-models` |

- Outside 85 x 65 x 23 mm (without the lugs), wall 2 mm, 0.5 mm play around the board, outer corners R3.
- **Base** (printed on its floor): the board lies on four standoffs 7 mm above the floor, its top side 10.6 mm above the layout (THT pins reach 2.4 mm below the board). Its walls end flush with the board's top side. Two lugs on the centre line of the base, left and right (5 mm thick), screw the housing under the layout with the board inside: the left one (16 mm wide, rounded into the wall) sticks out 18 mm with a slot along the housing, the right one sticks out 12 mm with a slot across it and is the connector for an expansion at the same time (see below). 4 mm travel each, wood screws 3.5-4 mm, countersunk head up to 8 mm.
- **Lid** (printed upside down on its top) and **screws**: all threads are standard heat-set inserts M3 x 5.7 mm (hole 4.0 mm, 7 mm deep, so 1.3 mm room for the screw tip; 2 mm floor below), in the four standoffs and in the domes at H5/H6 (8 mm diameter). Parameters `insert_d`, `insert_depth`.
  - H2 (back right) and H3 (front left) hold the lid: M3x14 or M3x16 socket head screws (ISO 4762) from the top, in counterbores of the lid top, through the lid pillars and the board into the inserts. The lid comes off while the base stays on the layout.
  - H1 (back left) and H4 (front right) hold the board: M3x6 or M3x8 screws from the top through the board into the inserts. With the lid off, the board comes out after these two. (The lid pillars are at H2/H3 because a pillar at H4 would reach into the IO opening.)
  - Centring: the base has a lip at the inside of its wall (0.8 mm, 2 mm high, left out at the openings), the lid wall a matching groove (0.2 mm play). The parting line is at the board's top side.
- **Openings**: supply and bus terminals in one slot along the back edge of the lid, open to the top (one slot, no thin webs between the plugs); in the base the slot goes down to 3.6 mm below the board's top side (2 mm below its underside), because the plugs reach below the board (seen on board 0.1) (the plugs sit on the board level and stand 3 mm into the wall: MSTB 2,5 plug 15 mm high, sticks out of the lid a little; MC 1,5 plug 11.1 mm high), USB-C in the left wall (12.5 x 7 mm, corners R3, so the plug head goes in), expansion socket in the right wall, the IO field in the lid (servo plugs).
- **Blind cover** (`blende.stl`, printed upside down on its top): fills the lid opening of the IO field flush with the lid and leaves only a window for the pins (41.5 x 8.6 mm, 16 servo plugs side by side). A collar goes from the window down to 0.4 mm above the board, so the housing stays closed. Two domes stand on the board at H5 and H6; two M3x14 or M3x16 socket head screws go through cover and board into the inserts in the domes of the base. Take it out for the screw terminal board.
- **Screw terminal board** (optional, plugs onto the IO field): the lid opening (62.4 x 12.4 mm, x 9.5-71.9, y 1.8-14.2 from the lower left board corner) takes it, so the board may be at most about 61.4 x 11.4 mm, with M3 holes at H5 and H6 (53.10 mm apart). Under H5 and H6 the base has domes with M3 inserts. Sitting on the pin headers (2.5 mm plastic + 8.5 mm female header), its top is about flush with the lid; spacers 11 mm between the boards, M3x18 or M3x20 screws from the top.
- **Expansion interface** (right side), so that an expansion housing and its board go on in one push:
  - the right lug is a dovetail: 5 mm high, 14.4 mm wide at the bottom and 16.0 mm at the top, 12 mm out of the wall, centred on the centre line (30 mm from the front board edge, 32.5 mm from the front outside face), 1 mm chamfer at the tip. The expansion base needs a matching dovetail groove (0.2 mm play), open to the bottom, to the top and to the left. It lines up both housings in side and height before the pins reach J7 and holds them together. Screw the module down first, then push the expansion on;
  - the J7 opening goes down to 8.8 mm above the layout (13.8 mm wide, y 22.2-36.0 from the front board edge), so the expansion board can reach into the housing with a tongue (at most 13.4 mm wide, top side 10.6 mm above the layout like the module board) carrying an angled 2x5 pin header (6 mm pins) flush with its edge;
  - pushed in until the tongue touches the module board's edge, the pins reach 3.6 mm into the W+P 154 socket (contact clip at 1-2.4 mm) and 5.3 mm into the Wurth socket. A header overhanging the tongue's edge by up to 2 mm goes deeper.
- **Lid**: the Ident button sticks out 0.6 mm; light tubes over the three LEDs; guide tubes for Reset and Boot, press them with a paper clip; engraved labels (0.4 mm deep, DejaVu Sans Bold, capital height at least 2.8 mm so a 0.4 mm nozzle prints them readable; S/+/- only 2.4 mm, they keep the 2.54 mm pitch of the pin rows).
- The 3D models of the USB-C socket, the Reset and Boot buttons, U1 and F1 are missing in the KiCad library; their places were checked by hand.

## Connectors and jumpers

- **Supply**:
  - 12-24 V, polarity protected. The TVS diode clamps above 24 V.
  - The switching regulator makes 5 V / 3 A for the IOs, servos and expansions.
  - A 3.3 V regulator for the controller runs from 5 V or from USB, so the board can be flashed without the power supply. USB does not feed the 5 V rail.
- **Bus 1 / Bus 2**:
  - CAN H, CAN L, DCC A, DCC B, for looping through. KNX cable: red/black CAN, yellow/white DCC.
  - DCC is only looped through.
- **JP1**: 120 Ω CAN termination. Close it only on the last module of the bus.
- **Expansion connector** (2x5, angled, right edge):
  - 1/2 supply voltage, 3/4 GND, 5/6 +5 V;
  - 7 SDA, 8 SCL (5 V);
  - 9 INT (open drain, pull-up on the board), 10 reserve.
- **USB-C**: for flashing and the serial monitor.
  - An empty controller starts the DFU bootloader by itself.
  - Later the firmware jumps to the bootloader when Ident is held during reset.
  - The Boot button only works after the option byte nBOOT_SEL is set to 0.
- **SWD** (3V3, SWDIO, SWCLK, NRST, GND) and **UART** (TX, RX, GND): solder pads for debugging.
- **Ident button**:
  - a short press shows the board in the web interface;
  - holding it for 10 s makes a factory reset.

  The **Status LED** blinks when the web interface identifies the board.

## Next variant

Notes for a board after 0.1, nothing changed in the generator yet.

- **STM32G0B1CET6 instead of G0B1CBT6** (LCSC C5270267, same LQFP-48 and pins, same STM32duino variant): 512 KB flash
  with two banks instead of 128 KB. For firmware updates over the CAN bus the running firmware writes the new image into
  the other bank and swaps the banks after the CRC check; the modules keep working during the transfer and a bad image
  never starts. With the G0B1CBT6 of board 0.1 an own bootloader in the first 16 KB does the update instead (application
  up to 112 KB, 76 KB today). Plan of the updates: `MobaStation/docs/station-board-plan.md`.
  Price and stock on 2026-11-24 (from search results, the LCSC page shows them only in the browser, check again before
  ordering): G0B1CBT6 C2847904 about 1,990 in stock, 1.79 USD each, 1.16 USD at 1000+; G0B1CET6 C5270267 **out of stock**,
  last prices about 7.79 USD each, 3.02 USD at 200+. TME lists it at about 4.69 USD, hardly available.
  In `gen_schematic.py`: the value of U3 and its LCSC number, the symbol `MCU_ST_STM32G0:STM32G0B1CETx`.
