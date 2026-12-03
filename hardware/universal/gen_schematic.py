#!/usr/bin/env python3
"""
MobaBus universal module: STM32G0B1CBT6 with CAN, 16 IOs, I2C expansion connector and
EEPROM. Writes universal.kicad_sch from the parts and nets below (generic part in
../tools/kicadgen.py).

    python3 gen_schematic.py              writes universal.kicad_sch and expected_nets.json
    python3 gen_schematic.py --pins LIB:SYMBOL   lists the pins of a library symbol

(c) 2026, Markus Mair. This file is part of the MobaBus Project, GPL-3.0-or-later.
"""
import os, sys

BOARD_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(BOARD_DIR, '..', 'tools'))
from kicadgen import *  # noqa: F401,F403
import kicadgen

kicadgen.configure(BOARD_DIR, 'universal', 'MobaBus Universalmodul',
                   ['STM32G0B1CBT6, CAN (FDCAN1 + TJA1051T/3), 16 IOs, I2C-Erweiterung, EEPROM AT24C64D',
                    'Versorgung 12-24 V -> 5 V / 3 A, 3,3 V fuer den Controller, USB-C (DFU)'],
                   '2026-11-19', '0.1')

#IO n of the board -> controller pin, PWM timer channel (STM32duino pin name), ADC
IOS = [
    ('PA0', 'TIM2_CH1', 'PA0', True),
    ('PA1', 'TIM2_CH2', 'PA1', True),
    ('PA2', 'TIM2_CH3', 'PA2', True),
    ('PA3', 'TIM2_CH4', 'PA3', True),
    ('PB15', 'TIM15_CH2', 'PB15_ALT2', False),     # PA4 is only 3.6 V tolerant (TT_a)
    ('PA6', 'TIM16_CH1', 'PA6_ALT1', True),
    ('PA7', 'TIM17_CH1', 'PA7_ALT3', True),
    ('PB0', 'TIM3_CH3', 'PB0_ALT1', True),
    ('PB1', 'TIM3_CH4', 'PB1_ALT1', True),
    ('PB3', 'TIM1_CH2', 'PB3', False),
    ('PB4', 'TIM3_CH1', 'PB4', False),
    ('PB5', 'TIM3_CH2', 'PB5', False),
    ('PB8', 'TIM4_CH3', 'PB8', False),
    ('PB9', 'TIM4_CH4', 'PB9', False),
    ('PB13', 'TIM1_CH1N', 'PB13', False),
    ('PB14', 'TIM15_CH1', 'PB14_ALT1', False),
]

#other controller pins
MCU_PINS = {
    'PD0': 'CAN_RX', 'PD1': 'CAN_TX',               # FDCAN1
    'PB6': 'SCL3', 'PB7': 'SDA3',                   # I2C1 -> PCA9306 -> expansion connector
    'PB10': 'EE_SCL', 'PB11': 'EE_SDA',             # I2C2, EEPROM
    'PA11': 'USB_DM', 'PA12': 'USB_DP',             # symbol pin names 'PA9/PA11', 'PA10/PA12'
    'PA13': 'SWDIO', 'PA14': 'SWCLK',               # PA14 is BOOT0 too
    'PA9': 'UART_TX', 'PA10': 'UART_RX',            # USART1, debug output
    'PF0': 'HSE_IN', 'PF1': 'HSE_OUT', 'PF2': 'NRST',
    'PC13': 'BTN_IDENT', 'PC6': 'LED_STATUS', 'PC7': 'LED_CAN',
    'PB12': 'EXP_INT', 'PB2': 'EXP_RES',
    #unused: PA4/PA5 are only 3.6 V tolerant, PA8 has the UCPD dead battery pull-down,
    #PD2/PD3 (USB-C PD pins) drive only 1-2 mA, the others are spare
    'PA4': 'NC', 'PA5': 'NC', 'PA8': 'NC', 'PA15': 'NC', 'PD2': 'NC', 'PD3': 'NC', 'PC14': 'NC', 'PC15': 'NC',
}

FP_R1206 = 'Resistor_SMD:R_1206_3216Metric'
FP_RARRAY = 'Resistor_SMD:R_Array_Convex_4x0603'
FP_HDR = 'Connector_PinHeader_2.54mm:PinHeader_1x%02d_P2.54mm_Vertical'
FP_BUS = 'Connector_Phoenix_MC:PhoenixContact_MC_1,5_4-G-3.5_1x04_P3.50mm_Horizontal'


#LCSC part numbers for the JLCPCB assembly, by (value, footprint). Parts without a number are
#soldered by hand (connectors, pin headers, the tall Ident button) and stay out of the assembly.
LCSC = {
    ('PTC 2 A 33 V', 'Fuse:Fuse_1812_4532Metric'): 'C18198343',
    ('AO3407A', FP_SOT23): 'C347478',
    ('BZT52C15', FP_SOD123): 'C19077412',
    ('SMBJ24CA', 'Diode_SMD:D_SMB'): 'C908853',
    ('47u 35V', 'Capacitor_SMD:CP_Elec_6.3x7.7'): 'C47023116',
    ('10u 50V', FP_C1206): 'C13585',
    ('100n 50V', FP_C): 'C14663',
    ('100n', FP_C): 'C14663',
    ('1u', FP_C): 'C15849',
    ('4.7u', FP_C): 'C19666',
    ('20p', FP_C): 'C1648',
    ('22u 25V', FP_C1206): 'C12891',
    ('LMR33630ADDA', 'Package_SO:Texas_HSOP-8-1EP_3.9x4.9mm_P1.27mm_ThermalVias'): 'C841384',
    ('6.8u 4.5A', 'Inductor_SMD:L_Sunlord_SWPA8040S'): 'C83465',
    ('100k 1%', FP_R): 'C25803',
    ('24.3k 1%', FP_R): 'C23348',
    ('AP2112K-3.3', 'Package_TO_SOT_SMD:SOT-23-5'): 'C51118',
    ('B5819W', FP_SOD123): 'C8598',
    ('1.5k', FP_R): 'C22843',
    ('gruen Power', FP_LED): 'C2297',
    ('blau Status', FP_LED): 'C84259',
    ('gelb CAN', FP_LED): 'C2296',
    ('TJA1051T/3', FP_SOIC8): 'C38695',
    ('NUP2105LT1G', FP_SOT23): 'C14486',
    ('120', FP_R1206): 'C17909',
    ('STM32G0B1CBT6', 'Package_QFP:LQFP-48_7x7mm_P0.5mm'): 'C2847904',
    ('8 MHz 12pF', 'Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm'): 'C2842191',
    ('USB-C', 'Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12'): 'C165948',
    ('USBLC6-2SC6', 'Package_TO_SOT_SMD:SOT-23-6'): 'C2687116',
    ('5.1k', FP_R): 'C23186',
    ('AT24C64D', FP_SOIC8): 'C6487',
    ('4.7k', FP_R): 'C23162',
    ('PCA9306DCUR', 'Package_SO:VSSOP-8_2.3x2mm_P0.5mm'): 'C33196',
    ('200k', FP_R): 'C25811',
    ('10k', FP_R): 'C25804',
    ('1k', FP_R): 'C21190',
    ('470', FP_R): 'C23179',
    ('Reset', 'Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A'): 'C318884',
    ('Boot', 'Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A'): 'C318884',
    ('4x100', FP_RARRAY): 'C25506',
}
#soldered by hand (no LCSC number): manufacturer and part number for the order at Mouser
HAND = {
    ('Versorgung 12-24 V', 'Connector_Phoenix_MSTB:PhoenixContact_MSTBA_2,5_2-G-5,08_1x02_P5.08mm_Horizontal'):
        ('Phoenix Contact', '1757242'),
    ('Bus 1', FP_BUS): ('Phoenix Contact', '1844236'),
    ('Bus 2', FP_BUS): ('Phoenix Contact', '1844236'),
    ('Erweiterung', 'Connector_PinSocket_2.54mm:PinSocket_2x05_P2.54mm_Horizontal'): ('Wurth Elektronik', '613010243121'),
    ('Ident', 'Button_Switch_THT:SW_PUSH_6mm_H13mm'): ('Diptronics', 'DTS-66N'),
}
kicadgen.PART_FIELDS = {k: {'LCSC': v} for k, v in LCSC.items()}
kicadgen.PART_FIELDS.update({k: {'Manufacturer': m, 'MPN': n} for k, (m, n) in HAND.items()})


def build():
    s = Sheet()
    R, C = 'Device:R', 'Device:C'

    def row(parts, x0, y, dx=10.16):
        """vertical two pin parts side by side: (ref, lib_id, value, fp, rotation, {pin: net}, props)"""
        for i, (ref, lib_id, value, fp, r, conns, props) in enumerate(parts):
            s.part(ref, lib_id, value, fp, x0 + i * dx, y, r, conns, props)

    #------------------------------------------------ power supply
    s.box('Versorgung 12-24 V -> 5 V / 3 A -> 3,3 V', 15, 15, 235, 140)
    s.part('J1', 'Connector_Generic:Conn_01x02', 'Versorgung 12-24 V',
           'Connector_Phoenix_MSTB:PhoenixContact_MSTBA_2,5_2-G-5,08_1x02_P5.08mm_Horizontal',
           38.1, 38.1, 0, {'1': 'VIN_RAW', '2': 'GND'})
    s.part('Q1', 'Transistor_FET:AO3401A', 'AO3407A', FP_SOT23, 76.2, 38.1, 0,
           {'G': 'Q1_G', 'S': 'VSUP', 'D': 'VIN_F'}, {'Note': 'Verpolschutz, P-MOSFET 30 V, U_GS 20 V'})
    row([
        ('F1', 'Device:Polyfuse', 'PTC 2 A 33 V', 'Fuse:Fuse_1812_4532Metric', 0, {'1': 'VIN_RAW', '2': 'VIN_F'}, {}),
        ('R1', R, '10k', FP_R, 0, {'1': 'Q1_G', '2': 'GND'}, {}),
        ('D2', 'Device:D_Zener', 'BZT52C15', FP_SOD123, 270, {'1': 'VSUP', '2': 'Q1_G'}, {}),
        ('D1', 'Device:D_TVS', 'SMBJ24CA', 'Diode_SMD:D_SMB', 90, {'1': 'VSUP', '2': 'GND'}, {}),
        ('C1', 'Device:C_Polarized', '47u 35V', 'Capacitor_SMD:CP_Elec_6.3x7.7', 0, {'1': 'VSUP', '2': 'GND'}, {}),
        ('C2', C, '10u 50V', FP_C1206, 0, {'1': 'VSUP', '2': 'GND'}, {}),
        ('C3', C, '10u 50V', FP_C1206, 0, {'1': 'VSUP', '2': 'GND'}, {}),
        ('C4', C, '100n 50V', FP_C, 0, {'1': 'VSUP', '2': 'GND'}, {}),
    ], 106.68, 38.1)

    s.part('U1', 'Regulator_Switching:LMR33630ADDA', 'LMR33630ADDA',
           'Package_SO:Texas_HSOP-8-1EP_3.9x4.9mm_P1.27mm_ThermalVias', 45.72, 88.9, 0,
           {'1': 'GND', '9': 'GND', 'VIN': 'VSUP', 'EN': 'VSUP', 'PG': 'NC', 'FB': 'FB5',
            'VCC': 'U1_VCC', 'BOOT': 'U1_BOOT', 'SW': 'U1_SW'})
    row([
        ('C5', C, '100n', FP_C, 0, {'1': 'U1_BOOT', '2': 'U1_SW'}, {}),
        ('C6', C, '1u', FP_C, 0, {'1': 'U1_VCC', '2': 'GND'}, {}),
        ('L1', 'Device:L', '6.8u 4.5A', 'Inductor_SMD:L_Sunlord_SWPA8040S', 0,
         {'1': 'U1_SW', '2': '+5V'}, {'MPN': 'SWPA8040S6R8MT'}),
        ('R2', R, '100k 1%', FP_R, 0, {'1': '+5V', '2': 'FB5'}, {}),
        ('R3', R, '24.3k 1%', FP_R, 0, {'1': 'FB5', '2': 'GND'}, {'Note': '5.12 V'}),
        ('C7', C, '22u 25V', FP_C1206, 0, {'1': '+5V', '2': 'GND'}, {}),
        ('C8', C, '22u 25V', FP_C1206, 0, {'1': '+5V', '2': 'GND'}, {}),
        ('C9', C, '22u 25V', FP_C1206, 0, {'1': '+5V', '2': 'GND'}, {}),
    ], 81.28, 88.9)
    s.part('U2', 'Regulator_Linear:AP2112K-3.3', 'AP2112K-3.3', 'Package_TO_SOT_SMD:SOT-23-5', 172.72, 88.9, 0,
           {'VIN': 'V_LDO', 'EN': 'V_LDO', 'GND': 'GND', 'VOUT': '+3V3'})
    row([
        ('D3', 'Device:D_Schottky', 'B5819W', FP_SOD123, 270, {'1': 'V_LDO', '2': '+5V'}, {}),
        ('D4', 'Device:D_Schottky', 'B5819W', FP_SOD123, 270, {'1': 'V_LDO', '2': 'VBUS'}, {}),
        ('C10', C, '1u', FP_C, 0, {'1': 'V_LDO', '2': 'GND'}, {}),
        ('C11', C, '4.7u', FP_C, 0, {'1': '+3V3', '2': 'GND'}, {}),
    ], 195.58, 88.9)
    row([
        ('R4', R, '1.5k', FP_R, 0, {'1': '+5V', '2': 'LED_PWR'}, {}),
        ('D5', 'Device:LED', 'gruen Power', FP_LED, 90, {'1': 'GND', '2': 'LED_PWR'}, {}),
    ], 30.48, 125.73)
    s.flag('VSUP', 66.04, 120.65)
    s.flag('GND', 76.2, 120.65)
    s.flag('+5V', 86.36, 120.65)
    s.flag('VIN_RAW', 96.52, 120.65)
    s.flag('VBUS', 106.68, 120.65)
    s.flag('V_LDO', 116.84, 120.65)
    s.flag('I2C_EN', 546.1, 132.08)
    s.text('Q1 schuetzt vor Verpolung, D2 begrenzt U_GS. D1 klemmt ueber 24 V.\n'
           'D3/D4: der 3,3-V-Regler laeuft aus +5V oder aus USB, so laesst sich der\n'
           'Controller ohne Netzteil flashen. USB speist die 5-V-Schiene nicht.', 128, 118)

    #------------------------------------------------ CAN and bus
    s.box('CAN (MobaBus, 125 kbit/s) und Bus', 245, 15, 405, 140)
    s.part('U4', 'Interface_CAN_LIN:TJA1051T-3', 'TJA1051T/3', FP_SOIC8, 284.48, 58.42, 0,
           {'TXD': 'CAN_TX', 'RXD': 'CAN_RX', 'VCC': '+5V', 'VIO': '+3V3', 'GND': 'GND', 'S': 'GND',
            'CANH': 'CANH', 'CANL': 'CANL'})
    s.part('J2', 'Connector_Generic:Conn_01x04', 'Bus 1', FP_BUS, 360.68, 43.18, 0,
           {'1': 'CANH', '2': 'CANL', '3': 'DCCA', '4': 'DCCB'})
    s.part('J3', 'Connector_Generic:Conn_01x04', 'Bus 2', FP_BUS, 360.68, 66.04, 0,
           {'1': 'CANH', '2': 'CANL', '3': 'DCCA', '4': 'DCCB'})
    s.text('KNX-Kabel: rot/schwarz = CAN H/L, gelb/weiss = DCC A/B.\n'
           'DCC wird nur durchgeschleift.', 330, 83)
    row([
        ('C12', C, '100n', FP_C, 0, {'1': '+5V', '2': 'GND'}, {}),
        ('C13', C, '100n', FP_C, 0, {'1': '+3V3', '2': 'GND'}, {}),
    ], 259.08, 116.84)
    s.part('D6', 'Power_Protection:NUP2105L', 'NUP2105LT1G', FP_SOT23, 294.64, 114.3, 0,
           {'1': 'CANH', '2': 'CANL', '3': 'GND'})
    row([
        ('R5', R, '120', FP_R1206, 0, {'1': 'CANH', '2': 'CAN_TERM'}, {}),
        ('JP1', 'Jumper:Jumper_2_Open', 'CAN 120R', 'Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical',
         90, {'1': 'CAN_TERM', '2': 'CANL'}, {}),
    ], 335.28, 116.84)

    #------------------------------------------------ controller
    s.box('Controller STM32G0B1CBT6', 15, 150, 235, 330)
    conns = {'VDD': '+3V3', 'VBAT': '+3V3', 'VREF+': '+3V3', 'VSS': 'GND'}
    for n, (pin, _, _, _) in enumerate(IOS):
        conns[pin] = 'MCU_IO%d' % (n + 1)
    for pin, net in MCU_PINS.items():
        conns[{'PA11': 'PA9/PA11', 'PA12': 'PA10/PA12', 'PA9': 'PA9/UCPD1_DBCC1',
               'PA10': 'PA10/UCPD1_DBCC2'}.get(pin, pin)] = net
    s.part('U3', 'MCU_ST_STM32G0:STM32G0B1CBTx', 'STM32G0B1CBT6', 'Package_QFP:LQFP-48_7x7mm_P0.5mm',
           104.14, 236.22, 0, conns)
    row([
        ('C14', C, '100n', FP_C, 0, {'1': '+3V3', '2': 'GND'}, {}),
        ('C15', C, '4.7u', FP_C, 0, {'1': '+3V3', '2': 'GND'}, {}),
        ('C16', C, '100n', FP_C, 0, {'1': '+3V3', '2': 'GND'}, {'Note': 'VREF+'}),
        ('C17', C, '1u', FP_C, 0, {'1': '+3V3', '2': 'GND'}, {'Note': 'VREF+'}),
        ('C18', C, '100n', FP_C, 0, {'1': 'NRST', '2': 'GND'}, {}),
    ], 25.4, 309.88)
    s.part('Y1', 'Device:Crystal_GND24', '8 MHz 12pF', 'Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm',
           172.72, 177.8, 0, {'1': 'HSE_IN', '3': 'HSE_OUT', '2': 'GND', '4': 'GND'})
    row([
        ('C19', C, '20p', FP_C, 0, {'1': 'HSE_IN', '2': 'GND'}, {}),
        ('C20', C, '20p', FP_C, 0, {'1': 'HSE_OUT', '2': 'GND'}, {}),
    ], 193.04, 177.8)
    s.part('J4', 'Connector_Generic:Conn_01x05', 'SWD', FP_HDR % 5, 177.8, 215.9, 0,
           {'1': '+3V3', '2': 'SWDIO', '3': 'SWCLK', '4': 'NRST', '5': 'GND'}, {'Note': 'nur Loetpads'})
    s.part('J5', 'Connector_Generic:Conn_01x03', 'UART Debug', FP_HDR % 3, 177.8, 238.76, 0,
           {'1': 'UART_TX', '2': 'UART_RX', '3': 'GND'}, {'Note': 'nur Loetpads'})
    s.text('CAN: FDCAN1 an PD0/PD1, der Quarz macht den CAN-Takt genau.\n'
           'USB laeuft ueber HSI48 mit CRS. Leeres Flash startet den\n'
           'DFU-Bootloader von selbst. PA14 = SWCLK und BOOT0.', 150, 300)

    #------------------------------------------------ USB
    s.box('USB-C (Flashen per DFU, Debug)', 245, 150, 405, 245)
    s.part('J6', 'Connector:USB_C_Receptacle_USB2.0_16P', 'USB-C',
           'Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12', 271.78, 195.58, 0,
           {'A1': 'GND', 'A12': 'GND', 'B1': 'GND', 'B12': 'GND', 'SH': 'GND',
            'A4': 'VBUS', 'A9': 'VBUS', 'B4': 'VBUS', 'B9': 'VBUS', 'A5': 'USB_CC1', 'B5': 'USB_CC2',
            'A6': 'USB_DP', 'B6': 'USB_DP', 'A7': 'USB_DM', 'B7': 'USB_DM', 'A8': 'NC', 'B8': 'NC'})
    s.part('U5', 'Power_Protection:USBLC6-2SC6', 'USBLC6-2SC6', 'Package_TO_SOT_SMD:SOT-23-6',
           358.14, 180.34, 0, {'1': 'USB_DP', '6': 'USB_DP', '3': 'USB_DM', '4': 'USB_DM', '2': 'GND', '5': 'VBUS'})
    row([
        ('R6', R, '5.1k', FP_R, 0, {'1': 'USB_CC1', '2': 'GND'}, {}),
        ('R7', R, '5.1k', FP_R, 0, {'1': 'USB_CC2', '2': 'GND'}, {}),
        ('C21', C, '1u', FP_C, 0, {'1': 'VBUS', '2': 'GND'}, {}),
    ], 335.28, 220.98)

    #------------------------------------------------ I2C, EEPROM, expansion
    s.box('I2C: EEPROM und Erweiterungsbuchse (5 V)', 415, 15, 580, 245)
    s.part('U6', 'Memory_EEPROM:24LC64', 'AT24C64D', FP_SOIC8, 444.5, 63.5, 0,
           {'A0': 'GND', 'A1': 'GND', 'A2': 'GND', 'GND': 'GND', 'WP': 'GND', 'VCC': '+3V3',
            'SDA': 'EE_SDA', 'SCL': 'EE_SCL'})
    row([
        ('C22', C, '100n', FP_C, 0, {'1': '+3V3', '2': 'GND'}, {}),
        ('R8', R, '4.7k', FP_R, 0, {'1': '+3V3', '2': 'EE_SDA'}, {}),
        ('R9', R, '4.7k', FP_R, 0, {'1': '+3V3', '2': 'EE_SCL'}, {}),
    ], 485.14, 58.42)
    s.text('EEPROM an I2C2 (0x50), getrennt von der Erweiterung:\nkein Adresskonflikt mit PCA9685/MCP23017.', 425, 90)
    s.part('U7', 'Interface:PCA9306', 'PCA9306DCUR', 'Package_SO:VSSOP-8_2.3x2mm_P0.5mm', 444.5, 147.32, 0,
           {'GND': 'GND', 'VREF1': '+3V3', 'SCL1': 'SCL3', 'SDA1': 'SDA3', 'SCL2': 'SCL5', 'SDA2': 'SDA5',
            'VREF2': 'I2C_EN', 'EN': 'I2C_EN'})
    row([
        ('R10', R, '200k', FP_R, 0, {'1': '+5V', '2': 'I2C_EN'}, {}),
        ('C23', C, '100n', FP_C, 0, {'1': 'I2C_EN', '2': 'GND'}, {}),
        ('R11', R, '4.7k', FP_R, 0, {'1': '+3V3', '2': 'SDA3'}, {}),
        ('R12', R, '4.7k', FP_R, 0, {'1': '+3V3', '2': 'SCL3'}, {}),
        ('R13', R, '4.7k', FP_R, 0, {'1': '+5V', '2': 'SDA5'}, {}),
        ('R14', R, '4.7k', FP_R, 0, {'1': '+5V', '2': 'SCL5'}, {}),
    ], 474.98, 132.08)
    s.part('J7', 'Connector_Generic:Conn_02x05_Odd_Even', 'Erweiterung',
           'Connector_PinSocket_2.54mm:PinSocket_2x05_P2.54mm_Horizontal', 449.58, 210.82, 0,
           {'1': 'VSUP', '2': 'VSUP', '3': 'GND', '4': 'GND', '5': '+5V', '6': '+5V',
            '7': 'SDA5', '8': 'SCL5', '9': 'EXP_INT5', '10': 'EXP_RES5'})
    row([
        ('R15', R, '10k', FP_R, 0, {'1': '+5V', '2': 'EXP_INT5'}, {}),
        ('R16', R, '1k', FP_R, 0, {'1': 'EXP_INT5', '2': 'EXP_INT'}, {}),
        ('R17', R, '1k', FP_R, 0, {'1': 'EXP_RES5', '2': 'EXP_RES'}, {}),
    ], 500.38, 205.74)
    s.text('Buchse 2x5 abgewinkelt, rechter Rand, Erweiterungen sind verkettbar:\n'
           '1/2 V+, 3/4 GND, 5/6 +5V, 7 SDA, 8 SCL (5 V ueber PCA9306),\n'
           '9 INT (Open-Drain, gemeinsam), 10 Reserve. PB12/PB2 sind 5-V-fest.', 425, 175)

    #------------------------------------------------ operation
    s.box('Bedienung', 245, 255, 405, 330)
    row([
        ('SW1', 'Switch:SW_Push', 'Ident', 'Button_Switch_THT:SW_PUSH_6mm_H13mm', 90,
         {'1': 'BTN_IDENT', '2': 'GND'}, {'Note': 'langer Stoessel durch den Deckel'}),
        ('SW2', 'Switch:SW_Push', 'Reset', 'Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A', 90, {'1': 'NRST', '2': 'GND'}, {}),
        ('SW3', 'Switch:SW_Push', 'Boot', 'Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A', 90, {'1': 'BOOT_SW', '2': '+3V3'}, {}),
        ('R18', R, '470', FP_R, 0, {'1': 'BOOT_SW', '2': 'SWCLK'}, {}),
        ('R19', R, '10k', FP_R, 0, {'1': 'SWCLK', '2': 'GND'}, {}),
        ('R20', R, '1k', FP_R, 0, {'1': '+5V', '2': 'LED_ST_A'}, {}),
        ('D7', 'Device:LED', 'blau Status', FP_LED, 90, {'1': 'LED_STATUS', '2': 'LED_ST_A'}, {}),
        ('R21', R, '1k', FP_R, 0, {'1': '+5V', '2': 'LED_CAN_A'}, {}),
        ('D8', 'Device:LED', 'gelb CAN', FP_LED, 90, {'1': 'LED_CAN', '2': 'LED_CAN_A'}, {}),
    ], 259.08, 287.02, 15.24)
    s.text('Ident kurz: Board in der Web-Oberflaeche zeigen, 10 s: Werksreset.\n'
           'Status-/CAN-LED an +5V, Pin schaltet als Open-Drain nach GND.\n'
           'Boot nur mit Option-Byte nBOOT_SEL = 0, sonst: Ident beim Reset halten.', 250, 320)

    #------------------------------------------------ IOs
    s.box('16 IOs: Signal / +5V / GND (Servo-Belegung)', 15, 340, 580, 410)
    for a in range(4):
        conns = {}
        for i in range(4):
            n = a * 4 + i + 1
            conns[str(i + 1)] = 'MCU_IO%d' % n
            conns[str(8 - i)] = 'IO%d' % n
        s.part('RN%d' % (a + 1), 'Device:R_Pack04', '4x100', FP_RARRAY, 30.48 + a * 50.8, 360.68, 0, conns)
    s.text('100 Ohm in jeder IO-Leitung: Schutz bei Kurzschluss auf +5V.', 25, 395)
    for n in range(16):
        pin, tim, _, adc = IOS[n]
        s.part('J%d' % (10 + n), 'Connector_Generic:Conn_01x03',
               'IO%d %s %s%s' % (n + 1, pin, tim, ' ADC' if adc else ''), FP_HDR % 3,
               io_x(n), 360.68 + (n // 8) * 25.4, 0, {'1': 'IO%d' % (n + 1), '2': '+5V', '3': 'GND'})

    #------------------------------------------------ mechanics
    #H1-H4 board, H5/H6 for the optional screw terminal board on the IO headers
    for i in range(6):
        ref, value = 'H%d' % (i + 1), 'M3' if i < 4 else 'M3 Klemmenplatine'
        s.symbol(ref, 'Mechanical:MountingHole', value, 'MountingHole:MountingHole_3.2mm_M3',
                 160.02 + i * 10.16, 266.7, 0, in_bom=False)
        s.parts.append((ref, 'Mechanical:MountingHole', value, 'MountingHole:MountingHole_3.2mm_M3', {}))
    return s


def io_x(n):
    return 264.16 + (n % 8) * 25.4


if __name__ == '__main__':
    main(build)
