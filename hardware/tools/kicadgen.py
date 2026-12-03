#!/usr/bin/env python3
"""
Generic part of the MobaBus schematic generators: writes a KiCad 10 schematic from parts and nets.

The symbols come from the KiCad libraries (Flatpak org.kicad.KiCad, or KICAD_SYMBOL_DIR), every
pin gets a short wire with a net label or a power symbol, unused pins a no-connect flag. UUIDs
are derived from the references, so the PCB keeps its links when the schematic is generated again.

A board script calls configure(...) and main(build), build() returns a Sheet:

    python3 gen_schematic.py              writes <name>.kicad_sch and expected_nets.json
    python3 gen_schematic.py --pins LIB:SYMBOL   lists the pins of a library symbol

(c) 2026, Markus Mair. This file is part of the MobaBus Project, GPL-3.0-or-later.
"""
import copy, glob, json, math, os, re, sys, uuid

#set by configure()
HERE = None
NAME = None
TITLE = None
COMMENTS = []
DATE = None
REV = None
PAPER = 'A2'
UID_NS = None
ROOT = None
CHECK_FOOTPRINTS = True
PART_FIELDS = {}   #(value, footprint) -> {field: value}, e.g. Manufacturer and MPN
LIB_DIRS = []     #extra folders with <lib>.pretty, for check_footprints


def configure(here, name, title, comments, date, rev, paper='A2'):
    """project settings: folder, file name, title block, uuid namespace (from the name)"""
    global HERE, NAME, TITLE, COMMENTS, DATE, REV, PAPER, UID_NS, ROOT
    PAPER = paper
    HERE, NAME, TITLE, COMMENTS, DATE, REV = here, name, title, list(comments), date, rev
    UID_NS = 'mobabus-' + name
    ROOT = uid('root')


def symbol_dir():
    d = os.environ.get('KICAD_SYMBOL_DIR')
    if d:
        return d
    found = glob.glob(os.path.expanduser(
        '~/.local/share/flatpak/runtime/org.kicad.KiCad.Library.Symbols/*/*/active/files/symbols')) + \
        glob.glob('/var/lib/flatpak/runtime/org.kicad.KiCad.Library.Symbols/*/*/active/files/symbols') + \
        glob.glob('/usr/share/kicad/symbols')
    if not found:
        sys.exit('KiCad symbol libraries not found, set KICAD_SYMBOL_DIR')
    return found[0]


#---------------------------------------------------------------- s-expressions
class Q(str):
    """quoted string, kept exactly as in the file (escapes included)"""


def parse(text):
    stack = [[]]
    for m in re.finditer(r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()"]+', text):
        t = m.group(0)
        if t == '(':
            stack.append([])
        elif t == ')':
            node = stack.pop()
            stack[-1].append(node)
        elif t[0] == '"':
            stack[-1].append(Q(t[1:-1]))
        else:
            stack[-1].append(t)
    return stack[0][0]


def atom(a):
    if isinstance(a, Q):
        return '"%s"' % a.replace('\n', '\\n')
    if isinstance(a, float):
        return ('%.4f' % a).rstrip('0').rstrip('.')
    return str(a)


def dump(x, ind=0):
    if not isinstance(x, list):
        return atom(x)
    if all(not isinstance(i, list) for i in x):
        return '(' + ' '.join(atom(i) for i in x) + ')'
    s = '(' + atom(x[0])
    for i in x[1:]:
        if isinstance(i, list):
            s += '\n' + '\t' * (ind + 1) + dump(i, ind + 1)
        else:
            s += ' ' + atom(i)
    return s + '\n' + '\t' * ind + ')'


def find(node, key):
    return [c for c in node if isinstance(c, list) and c and c[0] == key]


def first(node, key):
    f = find(node, key)
    return f[0] if f else None


#---------------------------------------------------------------- library symbols
_libs = {}
_flat = {}


def library(name):
    if name not in _libs:
        _libs[name] = parse(open(os.path.join(symbol_dir(), name + '.kicad_sym'), encoding='utf-8').read())
    return _libs[name]


def lib_symbol(lib_id):
    """the symbol as it goes into lib_symbols: derived symbols flattened, name with library"""
    if lib_id in _flat:
        return _flat[lib_id]
    libname, name = lib_id.split(':')
    for s in find(library(libname), 'symbol'):
        if s[1] == name:
            break
    else:
        raise KeyError(lib_id)
    ext = first(s, 'extends')
    if ext:
        parent = ext[1]
        flat = copy.deepcopy(lib_symbol(libname + ':' + parent))
        flat[1] = Q(lib_id)
        for sub in find(flat, 'symbol'):
            sub[1] = Q(name + sub[1][len(parent):])
        props = [i for i, c in enumerate(flat) if isinstance(c, list) and c[0] == 'property']
        for p in find(s, 'property'):
            for i in props:
                if flat[i][1] == p[1]:
                    flat[i] = copy.deepcopy(p)
                    break
            else:
                flat.insert(props[-1] + 1, copy.deepcopy(p))
    else:
        flat = copy.deepcopy(s)
        flat[1] = Q(lib_id)
    _flat[lib_id] = flat
    return flat


def lib_pins(lib_id, unit=1):
    out = []
    for sub in find(lib_symbol(lib_id), 'symbol'):
        m = re.match(r'.*_(\d+)_(\d+)$', sub[1])
        u, style = int(m.group(1)), int(m.group(2))
        if u not in (0, unit) or style not in (0, 1):
            continue
        for p in find(sub, 'pin'):
            at = first(p, 'at')
            out.append(dict(type=p[1], x=float(at[1]), y=float(at[2]),
                            a=int(float(at[3])) if len(at) > 3 else 0,
                            name=str(first(p, 'name')[1]), num=str(first(p, 'number')[1]),
                            hidden=bool(first(p, 'hide')) or 'hide' in p))
    return out


def lib_prop(lib_id, key):
    for p in find(lib_symbol(lib_id), 'property'):
        if p[1] == key:
            return p
    return None


#---------------------------------------------------------------- geometry
def rot(dx, dy, r):
    """rotates a screen vector (y down) counter-clockwise by r degrees"""
    c, s = {0: (1, 0), 90: (0, 1), 180: (-1, 0), 270: (0, -1)}[r % 360]
    return dx * c + dy * s, -dx * s + dy * c


def snap(v):
    return round(v / 1.27) * 1.27


def uid(*key):
    return Q(str(uuid.uuid5(uuid.NAMESPACE_URL, UID_NS + '/' + '/'.join(map(str, key)))))


STUB = 2.54
POWER_NETS = {'GND': 'power:GND', '+5V': 'power:+5V'}


def effects(size=1.27, hide=False, justify=None, bold=False):
    font = ['font', ['size', size, size]]
    if bold:
        font.append(['bold', 'yes'])
    e = ['effects', font]
    if justify:
        e.append(['justify'] + justify.split())
    if hide:
        e.append(['hide', 'yes'])
    return e


#---------------------------------------------------------------- schematic content
class Sheet:
    def __init__(self):
        self.items = []
        self.used = []
        self.parts = []        # (ref, lib_id, value, footprint, props)
        self.expected = {}     # net -> set of 'REF.pin'
        self.pwr = 0

    def use(self, lib_id):
        if lib_id not in self.used:
            self.used.append(lib_id)

    def wire(self, x1, y1, x2, y2):
        self.items.append(['wire', ['pts', ['xy', x1, y1], ['xy', x2, y2]],
                           ['stroke', ['width', 0], ['type', 'default']], ['uuid', uid('w', x1, y1, x2, y2)]])

    def label(self, net, x, y, ox, oy):
        angle = {(-1, 0): 180, (1, 0): 0, (0, -1): 90, (0, 1): 270}[(ox, oy)]
        just = 'left bottom' if angle in (0, 90) else 'right bottom'
        self.items.append(['label', Q(net), ['at', x, y, angle], effects(justify=just),
                           ['uuid', uid('l', net, x, y)]])

    def no_connect(self, x, y):
        self.items.append(['no_connect', ['at', x, y], ['uuid', uid('nc', x, y)]])

    def text(self, s, x, y, size=1.27, bold=False):
        self.items.append(['text', Q(s), ['exclude_from_sim', 'no'], ['at', x, y, 0],
                           effects(size, justify='left bottom', bold=bold), ['uuid', uid('t', s[:40], x, y)]])

    def box(self, title, x1, y1, x2, y2):
        self.items.append(['rectangle', ['start', x1, y1], ['end', x2, y2],
                           ['stroke', ['width', 0], ['type', 'dash']], ['fill', ['type', 'none']],
                           ['uuid', uid('r', title)]])
        self.text(title, x1 + 2, y1 + 5, 2.54, True)

    def symbol(self, ref, lib_id, value, fp, x, y, r=0, props=None, in_bom=True, on_board=True,
               hide_value=False):
        self.use(lib_id)
        sym = ['symbol', ['lib_id', Q(lib_id)], ['at', x, y, r], ['unit', 1],
               ['exclude_from_sim', 'no'], ['in_bom', 'yes' if in_bom else 'no'],
               ['on_board', 'yes' if on_board else 'no'], ['dnp', 'no'], ['uuid', uid('s', ref)]]
        fields = [('Reference', ref), ('Value', value), ('Footprint', fp), ('Datasheet', ''),
                  ('Description', '')] + list((props or {}).items())
        for key, val in fields:
            lp = lib_prop(lib_id, key)
            px, py, pa = (0.0, 0.0, 0)
            hidden = key not in ('Reference', 'Value') or ref.startswith('#')
            if lp is not None:
                at = first(lp, 'at')
                px, py = rot(float(at[1]), -float(at[2]), r)
                pa = int(float(at[3])) if len(at) > 3 else 0
                if key == 'Value' and ref.startswith('#'):
                    hidden = hide_value
            if key == 'Description' and lp is not None:
                val = lp[2]
            sym.append(['property', Q(key), Q(val), ['at', round(x + px, 2), round(y + py, 2), pa],
                        effects(hide=hidden)])
        for p in lib_pins(lib_id):
            sym.append(['pin', Q(p['num']), ['uuid', uid('p', ref, p['num'])]])
        sym.append(['instances', ['project', Q(NAME), ['path', Q('/' + ROOT),
                                                       ['reference', Q(ref)], ['unit', 1]]]])
        self.items.append(sym)

    def power(self, net, x, y, ox, oy):
        """power symbol whose graphic points away from the wire end"""
        lib_id = POWER_NETS[net]
        pin = lib_pins(lib_id)[0]
        body = (math.cos(math.radians(pin['a'])), -math.sin(math.radians(pin['a'])))
        for r in (0, 90, 180, 270):
            bx, by = rot(*body, r)
            if round(bx) == ox and round(by) == oy:
                break
        self.pwr += 1
        #a sideways GND needs no text, the texts of neighbouring pins would overlap
        self.symbol('#PWR%03d' % self.pwr, lib_id, net, '', x, y, r, hide_value=net == 'GND' and r in (90, 270))

    def part(self, ref, lib_id, value, fp, x, y, r=0, conns=None, props=None, in_bom=True):
        """places a symbol and connects every pin: net label, power symbol or 'NC'"""
        conns = dict(conns or {})
        props = dict(props or {})
        for key, val in PART_FIELDS.get((value, fp), {}).items():
            props.setdefault(key, val)
        self.symbol(ref, lib_id, value, fp, x, y, r, props, in_bom)
        self.parts.append((ref, lib_id, value, fp, props or {}))
        pins = lib_pins(lib_id)
        done = {}
        for p in pins:
            net = conns.pop(p['num'], None)
            if net is None and p['name'] in conns and sum(q['name'] == p['name'] for q in pins) == 1:
                net = conns.pop(p['name'])
            dx, dy = rot(p['x'], -p['y'], r)
            px, py = snap(x + dx), snap(y + dy)
            if net is None:
                if p['type'] == 'no_connect':
                    continue
                stacked = done.get((px, py))
                if stacked is None:
                    raise SystemExit('%s: pin %s (%s) not connected' % (ref, p['num'], p['name']))
                net = stacked
            if net != 'NC':
                self.expected.setdefault(net, set()).add('%s.%s' % (ref, p['num']))
            if (px, py) in done:
                if done[(px, py)] != net:
                    raise SystemExit('%s: stacked pins with different nets at pin %s' % (ref, p['num']))
                continue
            done[(px, py)] = net
            if net == 'NC':
                self.no_connect(px, py)
                continue
            bx, by = rot(math.cos(math.radians(p['a'])), -math.sin(math.radians(p['a'])), r)
            ox, oy = -round(bx), -round(by)
            ex, ey = round(px + ox * STUB, 2), round(py + oy * STUB, 2)
            self.wire(px, py, ex, ey)
            if net in POWER_NETS:
                self.power(net, ex, ey, ox, oy)
            else:
                self.label(net, ex, ey, ox, oy)
        if conns:
            raise SystemExit('%s: unknown pins %s' % (ref, list(conns)))

    def flag(self, net, x, y):
        """PWR_FLAG on a net (the ERC needs a driver for power input pins)"""
        self.pwr += 1
        ref = '#FLG%03d' % self.pwr
        self.symbol(ref, 'power:PWR_FLAG', 'PWR_FLAG', '', x, y, 0)
        pin = lib_pins('power:PWR_FLAG')[0]
        px, py = x + pin['x'], y - pin['y']
        self.wire(px, py, px, py + STUB)
        if net in POWER_NETS:
            self.power(net, px, py + STUB, 0, 1)
        else:
            self.label(net, px, py + STUB, 0, 1)

    def write(self, path):
        title = ['title_block', ['title', Q(TITLE)], ['date', Q(DATE)], ['rev', Q(REV)],
                 ['company', Q('MobaBus')]] + [['comment', i + 1, Q(c)] for i, c in enumerate(COMMENTS)]
        libsyms = ['lib_symbols'] + [lib_symbol(l) for l in self.used]
        doc = ['kicad_sch', ['version', 20250114], ['generator', Q('eeschema')],
               ['generator_version', Q('9.0')], ['uuid', ROOT], ['paper', Q(PAPER)], title, libsyms]
        doc += self.items
        doc += [['sheet_instances', ['path', Q('/'), ['page', Q('1')]]], ['embedded_fonts', 'no']]
        with open(path, 'w', encoding='utf-8') as f:
            f.write(dump(doc) + '\n')



#---------------------------------------------------------------- common footprints
FP_R = 'Resistor_SMD:R_0603_1608Metric'
FP_C = 'Capacitor_SMD:C_0603_1608Metric'
FP_C1206 = 'Capacitor_SMD:C_1206_3216Metric'
FP_C1210 = 'Capacitor_SMD:C_1210_3225Metric'
FP_LED = 'LED_SMD:LED_0805_2012Metric'
FP_SOD123 = 'Diode_SMD:D_SOD-123'
FP_SOT23 = 'Package_TO_SOT_SMD:SOT-23'
FP_SOIC8 = 'Package_SO:SOIC-8_3.9x4.9mm_P1.27mm'
FP_JUMPER = 'Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical'
FP_SOCKET = 'Connector_PinSocket_2.54mm:PinSocket_1x%02d_P2.54mm_Vertical'


def footprint_dir():
    d = os.environ.get('KICAD_FOOTPRINT_DIR')
    if d:
        return d
    found = glob.glob(os.path.expanduser(
        '~/.local/share/flatpak/runtime/org.kicad.KiCad.Library.Footprints/*/*/active/files/footprints')) + \
        glob.glob('/var/lib/flatpak/runtime/org.kicad.KiCad.Library.Footprints/*/*/active/files/footprints') + \
        glob.glob('/usr/share/kicad/footprints')
    return found[0] if found else None


def check_footprints(s):
    """every footprint must exist in the KiCad library (or in a project library given as LIB_DIRS)"""
    d = footprint_dir()
    if d is None:
        print('KiCad footprint libraries not found, footprints not checked')
        return
    dirs = [d] + list(LIB_DIRS)
    missing = sorted({fp for _, _, _, fp, _ in s.parts if fp and not any(
        os.path.exists(os.path.join(x, fp.split(':')[0] + '.pretty', fp.split(':')[1] + '.kicad_mod'))
        for x in dirs)})
    if missing:
        raise SystemExit('footprints not found: %s' % missing)


def check_nets(s):
    """every net with a label must have at least two pins, else it is a typo"""
    bad = {n: sorted(p) for n, p in s.expected.items() if len(p) < 2}
    if bad:
        raise SystemExit('nets with only one pin: %s' % bad)


def main(build):
    if len(sys.argv) > 2 and sys.argv[1] == '--pins':
        for p in lib_pins(sys.argv[2]):
            print('%4s %-12s %-14s %7.2f %7.2f %3d%s' % (p['num'], p['name'], p['type'], p['x'], p['y'], p['a'],
                                                         ' hidden' if p['hidden'] else ''))
        return
    s = build()
    check_nets(s)
    if CHECK_FOOTPRINTS:
        check_footprints(s)
    s.write(os.path.join(HERE, NAME + '.kicad_sch'))
    with open(os.path.join(HERE, 'expected_nets.json'), 'w') as f:
        json.dump({n: sorted(p) for n, p in sorted(s.expected.items())}, f, indent=1)
    pro = os.path.join(HERE, NAME + '.kicad_pro')
    if not os.path.exists(pro):
        with open(pro, 'w') as f:
            json.dump({'meta': {'filename': NAME + '.kicad_pro', 'version': 3}}, f, indent=2)
    print('%d parts, %d nets -> %s.kicad_sch' % (len(s.parts), len(s.expected), NAME))


