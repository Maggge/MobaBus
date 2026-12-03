#!/usr/bin/env python3
"""
Compares the netlist exported by KiCad with expected_nets.json of the board generator.

    python3 ../tools/check_nets.py [BOARD_DIR]     (default: current folder)

BOARD_DIR holds <name>.kicad_pro, <name>.net (kicad-cli sch export netlist) and expected_nets.json.
"""
import glob, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kicadgen import parse, find, first

here = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else '.')
pro = glob.glob(os.path.join(here, '*.kicad_pro'))
if len(pro) != 1:
    sys.exit('%s: expected exactly one .kicad_pro' % here)
name = os.path.splitext(os.path.basename(pro[0]))[0]
exp = json.load(open(os.path.join(here, 'expected_nets.json')))
net = parse(open(os.path.join(here, name + '.net'), encoding='utf-8').read())
got = {}
for n in find(first(net, 'nets'), 'net'):
    nn = str(first(n, 'name')[1]).lstrip('/')
    got[nn] = sorted('%s.%s' % (first(x, 'ref')[1], first(x, 'pin')[1]) for x in find(n, 'node')
                     if not str(first(x, 'ref')[1]).startswith('#'))
bad = [n for n in exp if got.get(n) != exp[n]]
for n in bad:
    print('MISMATCH', n, 'expected', exp[n], 'got', got.get(n))
other = {n: p for n, p in got.items() if n not in exp and p and not n.startswith('unconnected-')}
for n, p in other.items():
    print('UNEXPECTED', n, p)
print('%s: %d nets expected, %d in the netlist, %d mismatches, %d unexpected'
      % (name, len(exp), len(got), len(bad), len(other)))
sys.exit(1 if bad or other else 0)
