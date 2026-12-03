#!/usr/bin/env python3
"""
MobaBus universal module: writes universal.kicad_pcb with the outline, all footprints of the
netlist (universal.net), their nets and a first placement by blocks. Routing comes after.

Runs with the Python of KiCad (pcbnew):

    flatpak run --command=python3 org.kicad.KiCad place_pcb.py

Board 80 x 60 mm, coordinates below are relative to its top left corner (x right, y down):
    top edge     supply and bus terminals (opening outwards), Ident button and LEDs on the right
    left edge    USB-C
    right edge   expansion connector 2x5 (angled socket)
    bottom       16 IO headers in one 3 x 16 field, H5/H6 for the screw terminal board

The schematic stays the source: footprints are linked to their symbols (path = symbol uuid),
so "Update PCB from Schematic" in KiCad works after changes.

(c) 2026, Markus Mair. This file is part of the MobaBus Project, GPL-3.0-or-later.
"""
import glob, os, sys
import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'tools'))
from kicadgen import parse, find, first  # noqa: E402

NAME = 'universal'
W, H = 80.0, 60.0
X0, Y0 = 100.0, 100.0          # board corner on the page
MARGIN = 3.0                   # no parts within 3 mm of the edge (housing wall), except edge connectors

FP_DIRS = [os.environ.get('KICAD_FOOTPRINT_DIR', '')] + glob.glob('/app/extensions/Library/footprints') + \
    glob.glob('/usr/share/kicad/footprints')

mm = pcbnew.FromMM


def pt(x, y):
    return pcbnew.VECTOR2I(mm(X0 + x), mm(Y0 + y))


#---------------------------------------------------------------- netlist
def read_netlist():
    net = parse(open(os.path.join(HERE, NAME + '.net'), encoding='utf-8').read())
    comps = {}
    for c in find(first(net, 'components'), 'comp'):
        ref = str(first(c, 'ref')[1])
        comps[ref] = dict(value=str(first(c, 'value')[1]), fp=str(first(c, 'footprint')[1]),
                          path=str(first(first(c, 'sheetpath'), 'tstamps')[1]) + str(first(c, 'tstamps')[1]))
    pads = {}
    for n in find(first(net, 'nets'), 'net'):
        name = str(first(n, 'name')[1])
        for x in find(n, 'node'):
            pads[(str(first(x, 'ref')[1]), str(first(x, 'pin')[1]))] = name
    return comps, pads


def load_fp(fpid):
    lib, name = fpid.split(':')
    for d in FP_DIRS:
        if d and os.path.isdir(os.path.join(d, lib + '.pretty')):
            fp = pcbnew.FootprintLoad(os.path.join(d, lib + '.pretty'), name)
            if fp:
                fp.SetFPID(pcbnew.LIB_ID(lib, name))
                return fp
    raise SystemExit('footprint %s not found' % fpid)


#---------------------------------------------------------------- placement table
# ref: (x, y, rotation, anchor). The anchor is a point of the courtyard box after the rotation:
# c centre, t/b/l/r middle of an edge, tl/tr/bl/br corners.
IO_X0 = 21.59                  # x of IO1, pitch 2.54
IO_Y = 49.53                   # y of the signal row
PLACE = {
    #mounting holes: board corners, H5/H6 left and right of the IO field
    'H1': (4, 4, 0, 'c'), 'H2': (W - 4, 4, 0, 'c'), 'H3': (4, H - 4, 0, 'c'), 'H4': (W - 4, H - 4, 0, 'c'),
    'H5': (IO_X0 - 7.5, IO_Y + 2.54, 0, 'c'), 'H6': (IO_X0 + 15 * 2.54 + 7.5, IO_Y + 2.54, 0, 'c'),

    #top edge: supply and bus, plug openings outwards
    'J1': (8.5, 0, 180, 'tl'), 'J2': (23, 0, 180, 'tl'), 'J3': (41, 0, 180, 'tl'),

    #power, below J1: input protection, buck (short hot loop: C4/C2 straight above VIN/GND of U1,
    #SW to L1 and C5 below), 3.3 V regulator. route_pcb.py routes this block by hand.
    'F1': (6.5, 16, 0, 'c'), 'Q1': (12.5, 16, 180, 'c'), 'D1': (19.5, 16, 0, 'c'),
    'D2': (27, 16, 0, 'c'), 'R1': (27, 19, 0, 'c'),
    'C1': (24, 23.5, 0, 'c'), 'C2': (9.6, 22.6, 0, 'c'), 'C3': (14.8, 22.6, 180, 'c'), 'C4': (9.9, 26, 0, 'c'),
    'U1': (8.5, 31, 270, 'c'), 'C5': (10.3, 36.3, 0, 'c'), 'C6': (7.8, 36.6, 270, 'c'),
    'R3': (5.2, 36.6, 270, 'c'), 'R2': (6.3, 39, 0, 'c'),
    'L1': (17.2, 33, 0, 'c'), 'C7': (23.5, 33, 90, 'c'), 'C8': (26.2, 33, 90, 'c'), 'C9': (28.9, 33, 90, 'c'),
    'U2': (19.5, 39.5, 0, 'c'), 'C10': (15.5, 39.5, 0, 'c'), 'D3': (24.5, 38.6, 0, 'c'), 'D4': (24.5, 41.4, 0, 'c'),
    'C11': (29, 38.6, 0, 'c'),

    #CAN behind the bus terminals
    'U4': (35, 16.5, 0, 'c'), 'C12': (33, 21, 0, 'c'), 'C13': (37, 21, 0, 'c'),
    'D6': (42, 16.5, 0, 'c'), 'R5': (46.5, 16.5, 90, 'c'), 'JP1': (50.5, 16.5, 0, 'c'),

    #controller in the middle, crystal on the left (PF0/PF1), decoupling below
    'U3': (42, 30, 0, 'c'),
    'Y1': (34, 29, 90, 'c'), 'C19': (34, 25.3, 0, 'c'), 'C20': (34, 32.7, 0, 'c'),
    'C18': (35.5, 37.5, 0, 'c'), 'C14': (39, 37.5, 0, 'c'), 'C15': (42, 37.5, 0, 'c'),
    'C16': (45, 37.5, 0, 'c'), 'C17': (48, 37.5, 0, 'c'),
    'J4': (45, 40.8, 90, 'c'),

    #USB-C on the left edge, ESD next to it
    'J6': (0, 45.5, 270, 'l'), 'U5': (13, 43, 0, 'c'), 'R6': (13, 46.5, 0, 'c'), 'R7': (16.5, 46.5, 0, 'c'),
    'C21': (16.5, 43, 90, 'c'),

    #EEPROM and I2C level shifter right of the controller, expansion connector on the right edge
    'U6': (51, 28, 90, 'c'), 'C22': (51, 33.5, 0, 'c'), 'R8': (48.6, 34, 90, 'c'), 'R9': (53.4, 34, 90, 'c'),
    'U7': (58.5, 23, 0, 'c'), 'R10': (58.5, 20, 0, 'c'), 'C23': (62, 20, 0, 'c'),
    'R11': (57, 27.5, 90, 'c'), 'R12': (59, 27.5, 90, 'c'), 'R13': (61, 27.5, 90, 'c'), 'R14': (63, 27.5, 90, 'c'),
    'R15': (59.5, 33, 90, 'c'), 'R16': (61.5, 33, 90, 'c'), 'R17': (63.5, 33, 90, 'c'),
    'J7': (W, 24, 180, 'tr'),

    #operation on the top right: Ident button, LEDs Status / CAN / Power in a row, reset, boot
    'SW1': (59, 3.5, 0, 'tl'),
    'D7': (60.5, 13.5, 0, 'c'), 'D8': (64.5, 13.5, 0, 'c'), 'D5': (68.5, 13.5, 0, 'c'),
    'R20': (60.5, 16.3, 0, 'c'), 'R21': (64.5, 16.3, 0, 'c'), 'R4': (68.5, 16.3, 0, 'c'),
    'SW2': (73.5, 13.5, 90, 'c'),
    'SW3': (59.5, 40, 0, 'c'), 'R18': (55.5, 34.5, 90, 'c'), 'R19': (57, 34.5, 90, 'c'),
    'J5': (70, 42, 90, 'c'),

    #IO protection arrays above the 3 x 16 header field
    'RN1': (IO_X0 + 1.5 * 2.54, 45, 0, 'c'), 'RN2': (IO_X0 + 5.5 * 2.54, 45, 0, 'c'),
    'RN3': (IO_X0 + 9.5 * 2.54, 45, 0, 'c'), 'RN4': (IO_X0 + 13.5 * 2.54, 45, 0, 'c'),
}
for n in range(16):
    PLACE['J%d' % (10 + n)] = ('pad1', IO_X0 + n * 2.54, IO_Y)


#function labels on the silkscreen (text, x, y), size 0.8 mm
LABELS = [
    ('-', 12.59, 13.2), ('+', 19.3, 13.2),
    ('B', 26.0, 12.3), ('A', 29.5, 12.3), ('L', 33.0, 12.3), ('H', 36.5, 12.3),
    ('B', 44.0, 12.3), ('A', 47.5, 12.3), ('L', 51.0, 12.3), ('H', 54.5, 12.3),
    ('CAN 120R', 50.5, 20.4),
    ('IDENT', 63.8, 2.2), ('ST', 60.5, 18.2), ('CAN', 64.5, 18.2), ('PWR', 68.5, 18.2), ('RST', 73.5, 18.8),
    ('BOOT', 61.0, 43.9), ('SWD', 36.5, 40.8), ('UART', 70.0, 44.6), ('EXP', 72.5, 23.0),
]


def courtyard(fp):
    cy = fp.GetCourtyard(pcbnew.F_CrtYd)
    bb = cy.BBox() if cy.OutlineCount() else fp.GetBoundingBox(False)
    return pcbnew.ToMM(bb.GetX()), pcbnew.ToMM(bb.GetY()), pcbnew.ToMM(bb.GetRight()), pcbnew.ToMM(bb.GetBottom())


def place(fp, spec):
    if spec[0] == 'pad1':
        _, x, y = spec
        fp.SetOrientationDegrees(0)
        fp.SetPosition(pt(x, y))
        return
    x, y, r, anchor = spec
    fp.SetOrientationDegrees(r)
    fp.SetPosition(pt(0, 0))
    x1, y1, x2, y2 = courtyard(fp)
    ax = {'l': x1, 'r': x2}.get(anchor[-1] if anchor[-1] in 'lr' else '', (x1 + x2) / 2)
    ay = {'t': y1, 'b': y2}.get(anchor[0] if anchor[0] in 'tb' else '', (y1 + y2) / 2)
    fp.SetPosition(pt(x - (ax - X0), y - (ay - Y0)))


#---------------------------------------------------------------- board
def design_rules():
    """net classes in the project file (JLCPCB: 0.15 mm clearance is safe, 0.5 mm pitch needs it)
    and a rule file: the 16 IO headers at 2.54 mm overlap with their courtyards on purpose"""
    import json
    pro = os.path.join(HERE, NAME + '.kicad_pro')
    data = json.load(open(pro)) if os.path.exists(pro) else {'meta': {'filename': NAME + '.kicad_pro', 'version': 3}}
    cls = dict(clearance=0.15, track_width=0.25, via_diameter=0.6, via_drill=0.3, diff_pair_gap=0.25,
               diff_pair_width=0.2, diff_pair_via_gap=0.25, microvia_diameter=0.3, microvia_drill=0.1,
               wire_width=6, bus_width=12, line_style=0)
    data['net_settings'] = {
        'classes': [dict(cls, name='Default', priority=2147483647),
                    dict(cls, name='Power', track_width=0.8, via_diameter=0.8, via_drill=0.4,
                         priority=0)],
        'meta': {'version': 4},
        'netclass_patterns': [{'netclass': 'Power', 'pattern': p} for p in
                              ('/VIN_RAW', '/VIN_F', '/VSUP', '/U1_SW', '+5V', 'GND')],
    }
    #JLCPCB 2 layers: 0.1 mm tracks are possible, Freerouting necks down to 0.125 at fine pitch pads
    rules = data.setdefault('board', {}).setdefault('design_settings', {}).setdefault('rules', {})
    rules.update(min_track_width=0.12, min_clearance=0.15, min_resolved_spokes=1, min_copper_edge_clearance=0.5)
    with open(pro, 'w') as f:
        json.dump(data, f, indent=2)
    with open(os.path.join(HERE, NAME + '.kicad_dru'), 'w') as f:
        f.write('(version 1)\n'
                '(rule "IO header field: courtyards overlap at 2.54 mm"\n'
                '\t(constraint courtyard_clearance)\n'
                '\t(severity ignore)\n'
                '\t(condition "(A.Reference == \'J1?\' || A.Reference == \'J2?\') && '
                '(B.Reference == \'J1?\' || B.Reference == \'J2?\')"))\n'
                '(rule "IO header field: outlines touch at 2.54 mm"\n'
                '\t(constraint silk_clearance)\n'
                '\t(severity ignore)\n'
                '\t(condition "(A.Reference == \'J1?\' || A.Reference == \'J2?\') && '
                '(B.Reference == \'J1?\' || B.Reference == \'J2?\')"))\n')


def outline(board):
    corners = [(0, 0), (W, 0), (W, H), (0, H)]
    for i in range(4):
        seg = pcbnew.PCB_SHAPE(board)
        seg.SetShape(pcbnew.SHAPE_T_SEGMENT)
        seg.SetStart(pt(*corners[i]))
        seg.SetEnd(pt(*corners[(i + 1) % 4]))
        seg.SetLayer(pcbnew.Edge_Cuts)
        seg.SetWidth(mm(0.1))
        board.Add(seg)


def zone(board, layer, net):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(net)
    z.SetLocalClearance(mm(0.2))
    z.SetMinThickness(mm(0.2))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)   #SMD solid, THT with spokes
    ol = z.Outline()
    ol.NewOutline()
    for x, y in [(0.3, 0.3), (W - 0.3, 0.3), (W - 0.3, H - 0.3), (0.3, H - 0.3)]:
        ol.Append(mm(X0 + x), mm(Y0 + y))
    board.Add(z)
    return z


def edge_keepout(board, d=0.7):
    """no tracks or vias within d of the edge (Freerouting gets it as keepout), pads and zones allowed"""
    for x1, y1, x2, y2 in [(0, 0, W, d), (0, H - d, W, H), (0, 0, d, H), (W - d, 0, W, H)]:
        z = pcbnew.ZONE(board)
        z.SetIsRuleArea(True)
        z.SetDoNotAllowTracks(True)
        z.SetDoNotAllowVias(True)
        z.SetDoNotAllowPads(False)
        z.SetDoNotAllowZoneFills(False)
        z.SetDoNotAllowFootprints(False)
        z.SetLayerSet(pcbnew.LSET.AllCuMask())
        ol = z.Outline()
        ol.NewOutline()
        for x, y in [(x1, y1), (x2, y1), (x2, y2), (x1, y2)]:
            ol.Append(mm(X0 + x), mm(Y0 + y))
        board.Add(z)


def silk(board, s, x, y, size=1.0, layer=pcbnew.F_SilkS):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(pt(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
    t.SetTextThickness(mm(size * 0.15))
    board.Add(t)


def main():
    design_rules()
    comps, pads = read_netlist()
    missing = sorted(set(comps) - set(PLACE))
    if missing:
        raise SystemExit('no place for %s' % missing)
    board = pcbnew.BOARD()
    ds = board.GetDesignSettings()
    ds.SetCopperLayerCount(2)
    nets = {}
    for name in sorted(set(pads.values())):
        ni = pcbnew.NETINFO_ITEM(board, name)
        board.Add(ni)
        nets[name] = ni
    for ref in sorted(comps):
        c = comps[ref]
        fp = load_fp(c['fp'])
        fp.SetReference(ref)
        fp.SetValue(c['value'])
        fp.SetPath(pcbnew.KIID_PATH(c['path']))
        board.Add(fp)
        place(fp, PLACE[ref])
        #no references on the silkscreen: JLCPCB places the SMD parts from the CPL file, the parts
        #soldered by hand get function labels (LABELS) instead
        fp.Reference().SetVisible(False)
        for p in fp.Pads():
            n = pads.get((ref, p.GetNumber()))
            if n:
                p.SetNet(nets[n])
    outline(board)
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        zone(board, layer, nets['GND'])
    edge_keepout(board)
    #IO numbers and row names for the header field
    for n in range(16):
        silk(board, str(n + 1), IO_X0 + n * 2.54, IO_Y - 2.2, 0.8)
    silk(board, 'S', IO_X0 - 2.6, IO_Y, 0.8)
    silk(board, '+', IO_X0 - 2.6, IO_Y + 2.54, 0.8)
    silk(board, '-', IO_X0 - 2.6, IO_Y + 5.08, 0.8)
    silk(board, 'MobaBus Universal 0.1', 40, H - 1.6, 1.0)
    for text, x, y in LABELS:
        silk(board, text, x, y, 0.8)
    path = os.path.join(HERE, NAME + '.kicad_pcb')
    board.SetFileName(path)
    pcbnew.SaveBoard(path, board)
    #check: parts within the margin (edge connectors and corner holes are allowed there)
    edge_ok = {'J1', 'J2', 'J3', 'J6', 'J7', 'H1', 'H2', 'H3', 'H4', 'SW1'}
    for fp in board.GetFootprints():
        x1, y1, x2, y2 = courtyard(fp)
        x1, y1, x2, y2 = x1 - X0, y1 - Y0, x2 - X0, y2 - Y0
        ref = fp.GetReference()
        if x1 < -0.01 or y1 < -0.01 or x2 > W + 0.01 or y2 > H + 0.01:
            print('OUTSIDE', ref, round(x1, 2), round(y1, 2), round(x2, 2), round(y2, 2))
        elif ref not in edge_ok and (x1 < MARGIN or y1 < MARGIN or x2 > W - MARGIN or y2 > H - MARGIN):
            print('MARGIN', ref, round(x1, 2), round(y1, 2), round(x2, 2), round(y2, 2))
    print('%d footprints, %d nets -> %s.kicad_pcb' % (len(comps), len(nets), NAME))


if __name__ == '__main__':
    main()
