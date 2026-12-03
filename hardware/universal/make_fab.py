#!/usr/bin/env python3
"""
MobaBus universal module: fabrication files for JLCPCB in fab/.

    python3 make_fab.py [BOARDS]          (default 5 boards, as in the JLCPCB order)

    fab/universal-gerber.zip   Gerber and drill files (2 layers), upload for the PCB order
    fab/universal-bom.csv      BOM for the assembly: Comment, Designator, Footprint, LCSC Part #
    fab/universal-cpl.csv      placement: Designator, Mid X, Mid Y, Layer, Rotation
    fab/universal-hand.csv     order list for the parts that are soldered by hand (Mouser BOM tool):
                               Mfr Part Number, Manufacturer, Quantity, Designators, Description,
                               LCSC Part # (the same or an equivalent part at LCSC)
    fab/universal-hand-lcsc.csv  the same for the LCSC BOM tool: LCSC Part Number, Quantity, Designator, Comment

Only parts with an LCSC number (field LCSC, set in gen_schematic.py) go into the assembly. The
others come from the fields Manufacturer and MPN (table HAND in gen_schematic.py) and from EXTRAS
(mating plugs, pin header strips, jumper).
The rotations get the usual JLCPCB corrections by footprint (ROTATION below); check them in
the placement preview of the JLCPCB order anyway.

(c) 2026, Markus Mair. This file is part of the MobaBus Project, GPL-3.0-or-later.
"""
import csv, glob, math, os, re, shutil, subprocess, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'tools'))
from kicadgen import parse, find, first  # noqa: E402

NAME = 'universal'
FAB = os.path.join(HERE, 'fab')
KICAD_CLI = os.environ.get('KICAD_CLI', 'flatpak run --command=kicad-cli org.kicad.KiCad').split()
LAYERS = 'F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts'

#not on the schematic: (manufacturer, part number, quantity per board, designators, description);
#order tools want a designator in every line
EXTRAS = [
    ('Phoenix Contact', '1757019', 1, 'P1', 'plug MSTB 2,5/ 2-ST-5,08 for J1 (supply)'),
    ('Phoenix Contact', '1840382', 2, 'P2 P3', 'plug MC 1,5/ 4-ST-3,5 for J2/J3 (bus)'),
    ('Wurth Elektronik', '61304011121', 2, 'J10-J25 JP1',
     'pin header 1x40 2.54 mm, cut into 16x 1x3 (J10-J25) and 1x2 (JP1)'),
    ('Wurth Elektronik', '60900213421', 1, 'JP1-cap', 'jumper 2.54 mm for JP1'),
]
#the same or equivalent parts at LCSC (same company as JLCPCB, can ship with the PCB order), by MPN
HAND_LCSC = {
    '1757242': 'C90074',            #Phoenix MSTBA 2,5/2-G-5,08
    '1844236': 'C480590',           #Phoenix MC 1,5/4-G-3,5
    '613010243121': 'C22373931',    #equivalent: Hong Cheng HC-PM254-8.5H-2x5PW, socket 2x5 right angle
    'DTS-66N': 'C2837523',          #equivalent: Kinghelm KH-6X6X13H-TJ, 6x6 mm, 13 mm high, THT
    '1757019': 'C90073',            #Phoenix MSTB 2,5/2-ST-5,08
    '1840382': 'C480547',           #Phoenix MC 1,5/4-ST-3,5
    '61304011121': 'C2337',         #equivalent: BOOMELE 1x40 2.54 mm pin header
    '60900213421': 'C100114',       #equivalent: BOOMELE jumper 2.54 mm, closed
}
#solder pads only, nothing to order
PADS_ONLY = ('J4', 'J5')

#footprint name (regex) -> degrees added to the KiCad rotation for the JLCPCB part models; the first
#match counts. Checked in the placement preview of the JLCPCB order (2026-11-23): pin 1 marker of
#the model on pin 1 of the footprint, the + of C1 on the + pad.
ROTATION = [
    (r'^SOT-23-[56]', 270),
    (r'^SOT-23', 180),
    (r'^SOIC-', 270),
    (r'^LQFP-', 270),
    (r'^VSSOP-', 180),
    (r'^R_Array_Convex_', 90),
    (r'^Crystal_SMD_3225', 180),
]
#some part models differ from others in the same package: degrees by LCSC number, instead of ROTATION
ROTATION_PART = {
    'C14486': 270,      #NUP2105L (D6): the SOT-23 model lies 90 degrees off the one of the AO3407A
}
#model origin off the footprint origin: shift in mm in footprint coordinates (before the rotation)
OFFSET = {
    'USB_C_Receptacle_HRO_TYPE-C-31-M-12': (0.0, -1.5),     #towards the pads
}


def cli(*args):
    subprocess.run(KICAD_CLI + list(args), check=True, stdout=subprocess.DEVNULL)


def components():
    net = parse(open(os.path.join(HERE, NAME + '.net'), encoding='utf-8').read())
    out = {}
    for c in find(first(net, 'components'), 'comp'):
        fields = {}
        f = first(c, 'fields')
        for x in (find(f, 'field') if f else []):
            fields[str(first(x, 'name')[1])] = str(x[2]) if len(x) > 2 else ''
        out[str(first(c, 'ref')[1])] = dict(value=str(first(c, 'value')[1]), fp=str(first(c, 'footprint')[1]),
                                            lcsc=fields.get('LCSC', ''), mfr=fields.get('Manufacturer', ''),
                                            mpn=fields.get('MPN', ''))
    return out


def natural(ref):
    m = re.match(r'([A-Z]+)(\d+)', ref)
    return (m.group(1), int(m.group(2))) if m else (ref, 0)


def main():
    boards = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    if os.path.isdir(FAB):
        shutil.rmtree(FAB)
    gerber = os.path.join(FAB, 'gerber')
    os.makedirs(gerber)
    pcb = os.path.join(HERE, NAME + '.kicad_pcb')
    cli('pcb', 'export', 'gerbers', '--layers', LAYERS, '--no-x2', '-o', gerber + '/', pcb)
    cli('pcb', 'export', 'drill', '--format', 'excellon', '--excellon-units', 'mm', '--excellon-oval-format', 'route',
        '--drill-origin', 'plot', '--excellon-separate-th', '-o', gerber + '/', pcb)
    with zipfile.ZipFile(os.path.join(FAB, NAME + '-gerber.zip'), 'w', zipfile.ZIP_DEFLATED) as z:
        for f in sorted(glob.glob(os.path.join(gerber, '*'))):
            z.write(f, os.path.basename(f))

    comps = components()
    pos = os.path.join(FAB, 'pos.csv')
    cli('pcb', 'export', 'pos', '--format', 'csv', '--units', 'mm', '--side', 'both', '-o', pos, pcb)
    placed = {r['Ref']: r for r in csv.DictReader(open(pos, encoding='utf-8'))}
    os.remove(pos)

    groups = {}
    hand = []
    for ref in sorted(comps, key=natural):
        c = comps[ref]
        if ref.startswith('H'):
            continue
        if not c['lcsc']:
            if ref not in PADS_ONLY:
                hand.append(ref)
            continue
        #one line per LCSC number: JLCPCB warns when two lines match the same part
        g = groups.setdefault(c['lcsc'], dict(values=[], fp=c['fp'], refs=[]))
        if c['value'] not in g['values']:
            g['values'].append(c['value'])
        g['refs'].append(ref)

    with open(os.path.join(FAB, NAME + '-bom.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
        for lcsc, g in sorted(groups.items(), key=lambda kv: natural(kv[1]['refs'][0])):
            w.writerow([' / '.join(g['values']), ','.join(g['refs']), g['fp'].split(':')[-1], lcsc])

    missing = []
    with open(os.path.join(FAB, NAME + '-cpl.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
        for g in groups.values():
            for ref in g['refs']:
                p = placed.get(ref)
                if p is None:
                    missing.append(ref)
                    continue
                name = comps[ref]['fp'].split(':')[-1]
                rot = float(p['Rot'])
                x, y = float(p['PosX']), float(p['PosY'])
                if name in OFFSET:
                    #footprint coordinates have y down, the position file has y up
                    lx, ly = OFFSET[name]
                    a = math.radians(rot)
                    x += lx * math.cos(a) + ly * math.sin(a)
                    y -= -lx * math.sin(a) + ly * math.cos(a)
                lcsc = comps[ref]['lcsc']
                if lcsc in ROTATION_PART:
                    rot += ROTATION_PART[lcsc]
                else:
                    for pat, add in ROTATION:
                        if re.match(pat, name):
                            rot += add
                            break
                w.writerow([ref, '%.3fmm' % x, '%.3fmm' % y,
                            'Top' if p['Side'] == 'top' else 'Bottom', '%g' % (rot % 360)])

    #hand parts: the IO headers J10-J25 and JP1 are cut from the pin header strips in EXTRAS
    order = {}
    for ref in hand:
        c = comps[ref]
        if not c['mpn']:
            if c['fp'].startswith('Connector_PinHeader_2.54mm:'):
                continue
            raise SystemExit('%s (%s) has neither an LCSC number nor a part number' % (ref, c['value']))
        o = order.setdefault((c['mfr'], c['mpn']), dict(refs=[], desc=c['value'] + ', ' + c['fp'].split(':')[-1]))
        o['refs'].append(ref)
    with open(os.path.join(FAB, NAME + '-hand.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['Mfr Part Number', 'Manufacturer', 'Quantity', 'Designators', 'Description', 'LCSC Part #'])
        for (mfr, mpn), o in order.items():
            w.writerow([mpn, mfr, len(o['refs']) * boards, ' '.join(o['refs']), o['desc'], HAND_LCSC.get(mpn, '')])
        for mfr, mpn, qty, refs, desc in EXTRAS:
            w.writerow([mpn, mfr, qty * boards, refs, desc, HAND_LCSC.get(mpn, '')])
    #the same for the LCSC BOM tool: few columns, plain ASCII, no commas in the fields
    with open(os.path.join(FAB, NAME + '-hand-lcsc.csv'), 'w', newline='', encoding='ascii') as f:
        w = csv.writer(f)
        w.writerow(['LCSC Part Number', 'Quantity', 'Designator', 'Comment'])
        for (mfr, mpn), o in order.items():
            w.writerow([HAND_LCSC[mpn], len(o['refs']) * boards, ' '.join(o['refs']), o['desc'].split(',')[0]])
        for mfr, mpn, qty, refs, desc in EXTRAS:
            w.writerow([HAND_LCSC[mpn], qty * boards, refs, desc.split(' for ')[0].split(', cut')[0].replace(',', '.')])

    if missing:
        raise SystemExit('not on the board: %s' % missing)
    n = sum(len(g['refs']) for g in groups.values())
    print('%d assembled parts in %d BOM lines, %d hand order lines for %d boards -> fab/'
          % (n, len(groups), len(order) + len(EXTRAS), boards))


if __name__ == '__main__':
    main()
