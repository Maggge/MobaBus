#!/usr/bin/env python3
"""
MobaBus universal module: routing of universal.kicad_pcb in two steps around Freerouting.

    flatpak run --command=python3 org.kicad.KiCad route_pcb.py prepare
        hand routes for the power block (input path, buck hot loop, SW node, output; locked),
        a GND via next to every SMD GND pad (B.Cu and F.Cu are GND planes), then
        universal.dsn for Freerouting (GND included, the planes come on top)
    java -jar freerouting.jar -de universal.dsn -do universal.ses -mp 100
    flatpak run --command=python3 org.kicad.KiCad route_pcb.py import
        reads universal.ses, fills the zones, saves universal.kicad_pcb

Coordinates are relative to the board corner like in place_pcb.py.

(c) 2026, Markus Mair. This file is part of the MobaBus Project, GPL-3.0-or-later.
"""
import math, os, re, sys
import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
NAME = 'universal'
PCB = os.path.join(HERE, NAME + '.kicad_pcb')
X0, Y0 = 100.0, 100.0
W, H = 80.0, 60.0
mm = pcbnew.FromMM
VIA_D, VIA_DRILL = 0.6, 0.3
CLEAR = 0.2                     # a bit more than the 0.15 of the rules, for the fanout check

#net, width, points (a polyline)[, 'B' for B.Cu]
TRACKS = [
    #input: J1 -> F1 -> Q1 -> D1 and the buck input capacitors
    ('/VIN_RAW', 0.8, [(17.67, 10.55), (17.67, 13.0), (4.36, 13.0), (4.36, 16.0)]),
    ('/VIN_F', 0.8, [(8.64, 16.0), (11.56, 16.0)]),
    ('/VSUP', 0.8, [(13.44, 15.05), (15.2, 15.05), (16.15, 16.0), (17.35, 16.0), (17.35, 19.6), (16.28, 19.6),
                    (16.28, 22.6)]),
    ('/VSUP', 0.8, [(16.28, 19.6), (8.12, 19.6), (8.12, 26.0), (9.12, 26.0), (9.14, 28.3)]),
    ('/VSUP', 0.4, [(9.14, 27.3), (7.86, 27.3), (7.86, 28.3)]),
    ('/VSUP', 0.4, [(17.35, 17.9), (24.8, 17.9), (25.35, 17.3), (25.35, 16.0)]),      # zener D2
    #gate of Q1: VSUP encloses it, so it goes under it on B.Cu to D2/R1
    ('/Q1_G', 0.3, [(13.44, 16.95), (14.6, 18.2)]),
    ('/Q1_G', 0.3, [(14.6, 18.2), (27.0, 18.2)], 'B'),
    ('/Q1_G', 0.3, [(27.0, 18.2), (27.0, 17.7), (28.65, 16.6), (28.65, 16.0)]),
    ('/Q1_G', 0.3, [(27.0, 17.7), (26.17, 18.5), (26.17, 19.0)]),
    #hot loop GND: C2/C3/C4 straight to GND of U1
    ('GND', 0.8, [(13.33, 22.6), (11.08, 22.6), (10.67, 26.0), (10.41, 28.3)]),
    #SW node, boot capacitor, VCC, feedback divider
    ('/U1_SW', 1.0, [(10.41, 33.7), (14.2, 33.7)]),
    ('/U1_SW', 0.5, [(10.41, 33.7), (11.08, 36.3)]),
    ('/U1_BOOT', 0.4, [(9.14, 33.7), (9.53, 36.3)]),
    ('/U1_VCC', 0.4, [(7.86, 33.7), (7.80, 35.82)]),
    ('/FB5', 0.25, [(6.59, 33.7), (6.4, 34.8), (6.4, 38.4), (7.12, 39.0)]),
    ('/FB5', 0.25, [(6.4, 35.2), (5.2, 35.78)]),
    #output capacitors
    ('+5V', 0.8, [(20.2, 34.47), (28.9, 34.47)]),
    ('GND', 0.8, [(23.5, 31.53), (28.9, 31.53)]),
    #fine pitch GND pins the fanout does not reach: VSS of U3, GND of U7
    ('GND', 0.25, [(37.84, 30.25), (36.3, 30.25)]),
    ('GND', 0.25, [(57.1, 22.25), (56.0, 21.4)]),
]
#GND vias of the power block (the fanout below adds the others)
VIAS = [(12.2, 22.6), (11.9, 25.0), (24.85, 31.53), (27.55, 31.53), (23.5, 29.9), (8.4, 38.2), (4.3, 38.0),
        (21.65, 14.3), (36.3, 30.25), (56.0, 21.4)]
#signal vias of the hand routes (net, x, y)
SIGNAL_VIAS = [('/Q1_G', 14.6, 18.2), ('/Q1_G', 27.0, 18.2)]


def pt(x, y):
    return pcbnew.VECTOR2I(mm(X0 + x), mm(Y0 + y))


def add_track(board, net, width, a, b, layer=pcbnew.F_Cu):
    t = pcbnew.PCB_TRACK(board)
    t.SetStart(pt(*a))
    t.SetEnd(pt(*b))
    t.SetWidth(mm(width))
    t.SetLayer(layer)
    t.SetNet(net)
    t.SetLocked(True)
    board.Add(t)


def add_via(board, net, x, y, locked=True):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(pt(x, y))
    v.SetWidth(mm(VIA_D))
    v.SetDrill(mm(VIA_DRILL))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
    v.SetNet(net)
    v.SetLocked(locked)
    board.Add(v)


def rect_dist(px, py, x1, y1, x2, y2):
    dx = max(x1 - px, 0, px - x2)
    dy = max(y1 - py, 0, py - y2)
    return math.hypot(dx, dy)


def seg_dist(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    l2 = vx * vx + vy * vy
    t = 0 if l2 == 0 else max(0, min(1, ((px - ax) * vx + (py - ay) * vy) / l2))
    return math.hypot(px - ax - t * vx, py - ay - t * vy)


def fanout(board, gnd):
    """a via next to every SMD GND pad without one nearby, where no other net is close"""
    obstacles = []      # (kind, geometry, net)
    for fp in board.GetFootprints():
        for p in fp.Pads():
            bb = p.GetBoundingBox()
            obstacles.append(('r', (pcbnew.ToMM(bb.GetX()) - X0, pcbnew.ToMM(bb.GetY()) - Y0,
                                    pcbnew.ToMM(bb.GetRight()) - X0, pcbnew.ToMM(bb.GetBottom()) - Y0),
                              p.GetNetCode() if p.GetNetCode() else -1, p.HasHole()))
    vias = []
    for t in board.GetTracks():
        if t.GetClass() == 'PCB_VIA':
            vias.append((pcbnew.ToMM(t.GetPosition().x) - X0, pcbnew.ToMM(t.GetPosition().y) - Y0))
        else:
            obstacles.append(('s', (pcbnew.ToMM(t.GetStart().x) - X0, pcbnew.ToMM(t.GetStart().y) - Y0,
                                    pcbnew.ToMM(t.GetEnd().x) - X0, pcbnew.ToMM(t.GetEnd().y) - Y0,
                                    pcbnew.ToMM(t.GetWidth()) / 2), t.GetNetCode(), False))

    def free(x, y, r=VIA_D / 2, check_vias=True):
        if not (1.5 < x < W - 1.5 and 1.5 < y < H - 1.5):
            return False
        if check_vias:
            for vx, vy in vias:
                if math.hypot(vx - x, vy - y) < VIA_D + CLEAR:
                    return False
        for kind, g, net, hole in obstacles:
            if net == gnd.GetNetCode() and not (hole and check_vias):
                continue
            need = r + CLEAR + (0.25 if hole else 0)
            if kind == 'r':
                if rect_dist(x, y, *g) < need:
                    return False
            elif seg_dist(x, y, *g[:4]) < need + g[4]:
                return False
        return True

    added = 0
    for fp in board.GetFootprints():
        for p in fp.Pads():
            if p.GetNetCode() != gnd.GetNetCode() or p.HasHole() or not p.IsOnLayer(pcbnew.F_Cu) \
                    or (fp.GetReference(), p.GetNumber()) == ('U1', '9'):     # thermal vias of its own
                continue
            cx, cy = pcbnew.ToMM(p.GetPosition().x) - X0, pcbnew.ToMM(p.GetPosition().y) - Y0
            bb = p.GetBoundingBox()
            hw, hh = pcbnew.ToMM(bb.GetWidth()) / 2, pcbnew.ToMM(bb.GetHeight()) / 2
            sw = min(0.4, 2 * hw, 2 * hh)       # stub not wider than the pad (fine pitch)
            if any(rect_dist(vx, vy, cx - hw, cy - hh, cx + hw, cy + hh) < 1.2 for vx, vy in vias):
                continue
            done = False
            for d in (0.55, 0.9, 1.4):
                for ang in range(0, 360, 45):
                    ux, uy = math.cos(math.radians(ang)), math.sin(math.radians(ang))
                    x = cx + ux * (hw + d)
                    y = cy + uy * (hh + d)
                    stub = all(free(cx + (x - cx) * k / 20, cy + (y - cy) * k / 20, sw / 2, False)
                               for k in range(0, 21))
                    if free(x, y) and stub:
                        add_via(board, gnd, round(x, 3), round(y, 3), locked=False)
                        add_track(board, gnd, sw, (cx, cy), (round(x, 3), round(y, 3)))
                        vias.append((x, y))
                        added += 1
                        done = True
                        break
                if done:
                    break
            if not done:
                print('no GND via for %s pad %s' % (fp.GetReference(), p.GetNumber()))
    return added


def strip_blocks(dsn, regex):
    """removes every s-expression of the .dsn that starts with regex"""
    text = open(dsn, encoding='utf-8').read()
    out, i = [], 0
    pat = re.compile(regex)
    while True:
        m = pat.search(text, i)
        if not m:
            break
        depth, j = 0, m.start()
        while True:
            if text[j] == '(':
                depth += 1
            elif text[j] == ')':
                depth -= 1
                if depth == 0:
                    break
            j += 1
        out.append(text[i:m.start()])
        i = j + 1
    out.append(text[i:])
    open(dsn, 'w', encoding='utf-8').write(''.join(out))


def polylines(board):
    """TRACKS with every point snapped to the centre of a pad of its net (within 0.1 mm), and
    split where a pad centre or the start of another polyline lies on a segment: Freerouting
    counts a connection only at segment ends"""
    centres = {}
    for fp in board.GetFootprints():
        for p in fp.Pads():
            c = (pcbnew.ToMM(p.GetPosition().x) - X0, pcbnew.ToMM(p.GetPosition().y) - Y0)
            centres.setdefault(p.GetNetname(), []).append(c)

    def snap(net, q):
        for c in centres.get(net, []):
            if math.hypot(c[0] - q[0], c[1] - q[1]) < 0.1:
                return c
        return q
    lines = [(t[0], t[1], [snap(t[0], q) for q in t[2]], t[3] if len(t) > 3 else 'F') for t in TRACKS]
    out = []
    for net, w, pts, side in lines:
        stops = centres.get(net, []) + [l[2][0] for l in lines if l[0] == net] + [l[2][-1] for l in lines if l[0] == net]
        new = [pts[0]]
        for a, b in zip(pts, pts[1:]):
            inner = []
            for q in stops:
                if seg_dist(q[0], q[1], a[0], a[1], b[0], b[1]) < 0.02 and \
                        min(math.hypot(q[0] - a[0], q[1] - a[1]), math.hypot(q[0] - b[0], q[1] - b[1])) > 0.05:
                    inner.append((math.hypot(q[0] - a[0], q[1] - a[1]), q))
            new += [q for _, q in sorted(set(inner))] + [b]
        out.append((net, w, new, side))
    return out


def autoroute_settings(dsn):
    """the Freerouting defaults, written out so that build_pcb.sh can vary them from run to run"""
    text = open(dsn, encoding='utf-8').read()
    settings = '    (autoroute_settings (vias on) (via_costs 50) (plane_via_costs 5) (start_ripup_costs 100))\n'
    i = text.index('(structure') + len('(structure')
    text = text[:i] + '\n' + settings + text[i:]
    open(dsn, 'w', encoding='utf-8').write(text)


def prepare():
    board = pcbnew.LoadBoard(PCB)
    for t in list(board.GetTracks()):
        board.Remove(t)
    nets = board.GetNetsByName()
    for net, width, pts, side in polylines(board):
        n = nets[net]
        for a, b in zip(pts, pts[1:]):
            add_track(board, n, width, a, b, pcbnew.B_Cu if side == 'B' else pcbnew.F_Cu)
    for net, x, y in SIGNAL_VIAS:
        add_via(board, nets[net], x, y)
    for x, y in VIAS:
        add_via(board, nets['GND'], x, y)
    print('%d GND fanout vias' % fanout(board, nets['GND']))
    pcbnew.SaveBoard(PCB, board)
    dsn = os.path.join(HERE, NAME + '.dsn')
    if not pcbnew.ExportSpecctraDSN(board, dsn):
        raise SystemExit('DSN export failed')
    #no planes for Freerouting: with them it takes every GND via as connected, also where the fill
    #is cut into islands by tracks. Without them it connects every GND pad by traces.
    strip_blocks(dsn, r'\(plane\s')
    autoroute_settings(dsn)
    print('-> %s.dsn' % NAME)


def stitch(board, gnd, pitch=3.0):
    """GND vias where both planes are filled, so no island of a plane stays alone"""
    zones = {z.GetLayer(): z for z in board.Zones() if not z.GetIsRuleArea() and z.GetNetCode() == gnd.GetNetCode()}
    fills = [zones[l].GetFilledPolysList(l) for l in (pcbnew.F_Cu, pcbnew.B_Cu)]
    vias = [(pcbnew.ToMM(t.GetPosition().x) - X0, pcbnew.ToMM(t.GetPosition().y) - Y0)
            for t in board.GetTracks() if t.GetClass() == 'PCB_VIA']
    r = VIA_D / 2 + 0.3
    added = 0
    y = 2.0
    while y < H - 1.9:
        x = 2.0
        while x < W - 1.9:
            ring = [(x + r * math.cos(a * math.pi / 4), y + r * math.sin(a * math.pi / 4)) for a in range(8)]
            if all(f.Contains(pt(px, py)) for f in fills for px, py in ring + [(x, y)]) and \
                    all(math.hypot(vx - x, vy - y) > 1.5 for vx, vy in vias):
                add_via(board, gnd, round(x, 2), round(y, 2), locked=False)
                vias.append((x, y))
                added += 1
            x += pitch
        y += pitch
    return added


def connect_islands(board, gnd, step=0.4):
    """every filled island of the GND planes without a via gets one where the other plane is filled too"""
    zones = {z.GetLayer(): z for z in board.Zones() if not z.GetIsRuleArea() and z.GetNetCode() == gnd.GetNetCode()}
    vias = [t.GetPosition() for t in board.GetTracks() if t.GetClass() == 'PCB_VIA']
    added = 0
    r = VIA_D / 2 + 0.25
    for layer, other in ((pcbnew.F_Cu, pcbnew.B_Cu), (pcbnew.B_Cu, pcbnew.F_Cu)):
        fill = zones[layer].GetFilledPolysList(layer)
        ofill = zones[other].GetFilledPolysList(other)
        for i in range(fill.OutlineCount()):
            island = pcbnew.SHAPE_POLY_SET()
            island.AddOutline(fill.Outline(i))
            for h in range(fill.HoleCount(i)):
                island.AddHole(fill.Hole(i, h))
            if any(island.Contains(v) for v in vias):
                continue
            bb = fill.Outline(i).BBox()
            x1, y1 = pcbnew.ToMM(bb.GetX()) - X0, pcbnew.ToMM(bb.GetY()) - Y0
            x2, y2 = pcbnew.ToMM(bb.GetRight()) - X0, pcbnew.ToMM(bb.GetBottom()) - Y0
            found = None
            y = y1
            while y <= y2 and not found:
                x = x1
                while x <= x2:
                    ring = [(x, y)] + [(x + r * math.cos(a * math.pi / 4), y + r * math.sin(a * math.pi / 4))
                                       for a in range(8)]
                    if all(island.Contains(pt(*q)) and ofill.Contains(pt(*q)) for q in ring):
                        found = (x, y)
                        break
                    x += step
                y += step
            if found:
                add_via(board, gnd, round(found[0], 2), round(found[1], 2), locked=False)
                vias.append(pt(*found))
                added += 1
            else:
                print('GND island on %s at %.1f/%.1f without a via place' % (board.GetLayerName(layer), x1, y1))
    return added


def prune_islands(board, gnd):
    """removes the stitching vias of plane islands that only hang on each other (an enclosed piece
    of F.Cu stitched to an enclosed piece of B.Cu), the next fill drops those islands"""
    zones = {z.GetLayer(): z for z in board.Zones() if not z.GetIsRuleArea() and z.GetNetCode() == gnd.GetNetCode()}
    islands = []        # (layer, poly set)
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        fill = zones[layer].GetFilledPolysList(layer)
        for i in range(fill.OutlineCount()):
            ps = pcbnew.SHAPE_POLY_SET()
            ps.AddOutline(fill.Outline(i))
            for h in range(fill.HoleCount(i)):
                ps.AddHole(fill.Hole(i, h))
            islands.append((layer, ps))
    anchored = set()
    for fp in board.GetFootprints():
        for p in fp.Pads():
            if p.GetNetCode() != gnd.GetNetCode():
                continue
            c = p.GetPosition()
            bb = p.GetBoundingBox()
            d = max(bb.GetWidth(), bb.GetHeight()) // 2 + mm(0.35)
            probes = [c] + [pcbnew.VECTOR2I(c.x + dx, c.y + dy) for dx, dy in ((d, 0), (-d, 0), (0, d), (0, -d))]
            for k, (layer, ps) in enumerate(islands):
                if p.IsOnLayer(layer) and any(ps.Contains(q) for q in probes):
                    anchored.add(k)
    stitch_vias = []
    for t in board.GetTracks():
        if t.GetNetCode() != gnd.GetNetCode():
            continue
        if t.GetClass() == 'PCB_VIA':
            if not t.IsLocked():
                stitch_vias.append(t)
            continue
        for k, (layer, ps) in enumerate(islands):
            if t.GetLayer() == layer and (ps.Contains(t.GetStart()) or ps.Contains(t.GetEnd())):
                anchored.add(k)
    #vias with a track end on them belong to the routing, they anchor their islands too
    ends = {(t.GetStart().x, t.GetStart().y) for t in board.GetTracks() if t.GetClass() != 'PCB_VIA'} | \
           {(t.GetEnd().x, t.GetEnd().y) for t in board.GetTracks() if t.GetClass() != 'PCB_VIA'}
    links = []
    for v in stitch_vias:
        ks = [k for k, (layer, ps) in enumerate(islands) if ps.Contains(v.GetPosition())]
        if (v.GetPosition().x, v.GetPosition().y) in ends:
            anchored.update(ks)
        else:
            links.append((v, ks))
    changed = True
    while changed:
        changed = False
        for v, ks in links:
            if any(k in anchored for k in ks) and not all(k in anchored for k in ks):
                anchored.update(ks)
                changed = True
    removed = 0
    for v, ks in links:
        if not any(k in anchored for k in ks):
            board.Remove(v)
            removed += 1
    return removed


def do_import():
    board = pcbnew.LoadBoard(PCB)
    if not pcbnew.ImportSpecctraSES(board, os.path.join(HERE, NAME + '.ses')):
        raise SystemExit('SES import failed')
    board.BuildConnectivity()
    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(board.Zones())
    gnd = board.GetNetsByName()['GND']
    print('%d stitching vias' % stitch(board, gnd))
    filler.Fill(board.Zones())
    for _ in range(3):
        n = connect_islands(board, gnd)
        filler.Fill(board.Zones())
        print('%d vias for GND islands' % n)
        if not n:
            break
    board.BuildConnectivity()
    print('%d stitching vias of floating islands removed' % prune_islands(board, gnd))
    board.BuildConnectivity()
    filler.Fill(board.Zones())
    #vias that ended up touching nothing (their island was dropped)
    board.BuildConnectivity()
    conn = board.GetConnectivity()
    dangling = [t for t in board.GetTracks() if t.GetClass() == 'PCB_VIA' and not t.IsLocked()
                and t.GetNetCode() == gnd.GetNetCode()
                and not any(i.GetClass() == 'PAD' for i in conn.GetConnectedItems(t))]
    #Freerouting leaves a few pieces of 0.0002 mm between a via and a track: everything at one end of
    #the piece moves to the other end, then the piece goes
    tracks = [t for t in board.GetTracks() if t.GetClass() == 'PCB_TRACK']
    for t in tracks:
        a, b = t.GetStart(), t.GetEnd()
        if abs(a.x - b.x) + abs(a.y - b.y) >= mm(0.01) or t.IsLocked():
            continue
        for o in board.GetTracks():
            if o is t or o.GetNetCode() != t.GetNetCode():
                continue
            near = lambda q: abs(q.x - b.x) + abs(q.y - b.y) < mm(0.01)
            if o.GetClass() == 'PCB_VIA':
                if near(o.GetPosition()):
                    o.SetPosition(a)
                continue
            if near(o.GetStart()):
                o.SetStart(a)
            if near(o.GetEnd()):
                o.SetEnd(a)
        dangling.append(t)
    for v in dangling:
        board.Remove(v)
    print('%d dangling vias and empty tracks removed' % len(dangling))
    board.BuildConnectivity()
    filler.Fill(board.Zones())
    #a via needs copper on both sides: a plane fill, a pad or a track end on each layer (Freerouting
    #leaves some vias with an empty track on one side)
    zones = {z.GetLayer(): z for z in board.Zones() if not z.GetIsRuleArea() and z.GetNetCode() == gnd.GetNetCode()}
    for _ in range(3):
        ends = []
        for t in board.GetTracks():
            if t.GetClass() == 'PCB_TRACK':
                for q in (t.GetStart(), t.GetEnd()):
                    ends.append((q.x, q.y, t.GetLayer(), t.GetNetCode()))
        weak = []
        for v in board.GetTracks():
            if v.GetClass() != 'PCB_VIA' or v.IsLocked():
                continue
            q = v.GetPosition()
            r = mm(VIA_D / 2)
            #track ends of Freerouting are sometimes 0.1 um off the via centre
            layers = {l for x, y, l, n in ends if n == v.GetNetCode() and abs(x - q.x) <= r and abs(y - q.y) <= r}
            if v.GetNetCode() == gnd.GetNetCode():
                for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
                    if zones[layer].GetFilledPolysList(layer).Contains(q):
                        layers.add(layer)
            else:
                #a signal via may also sit on a pad
                for fp in board.GetFootprints():
                    for p in fp.Pads():
                        if p.GetNetCode() == v.GetNetCode() and p.HitTest(q):
                            layers.update(l for l in (pcbnew.F_Cu, pcbnew.B_Cu) if p.IsOnLayer(l))
            if len(layers) < 2:
                weak.append(v)
        for v in weak:
            board.Remove(v)
        print('%d vias with copper on one side only removed' % len(weak))
        if not weak:
            break
        board.BuildConnectivity()
        filler.Fill(board.Zones())
    #stubs that lost their via
    for _ in range(3):
        board.BuildConnectivity()
        conn = board.GetConnectivity()
        stubs = [t for t in board.GetTracks() if t.GetClass() == 'PCB_TRACK' and not t.IsLocked()
                 and conn.TestTrackEndpointDangling(t, False)]
        for t in stubs:
            board.Remove(t)
        print('%d dangling track stubs removed' % len(stubs))
        if not stubs:
            break
    board.BuildConnectivity()
    filler.Fill(board.Zones())
    pcbnew.SaveBoard(PCB, board)
    print('imported, zones filled -> %s.kicad_pcb' % NAME)


if __name__ == '__main__':
    {'prepare': prepare, 'import': do_import}[sys.argv[1]]()
