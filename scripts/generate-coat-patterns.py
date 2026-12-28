#!/usr/bin/env python3
"""Canonical approved coat artwork -> the built-in Shorthair and Orange & white looks (stdlib only)."""
import argparse, json
from pathlib import Path
import math
ROOT=Path(__file__).resolve().parents[1]
MILK=0xF2EEE4; GINGER=0xD8AA73; DARK=0x363536; SILVER=0xC2C5C1

def curve(a,b,c,d,t):
    u=1-t
    return (u*u*u*a[0]+3*u*u*t*b[0]+3*u*t*t*c[0]+t*t*t*d[0],u*u*u*a[1]+3*u*u*t*b[1]+3*u*t*t*c[1]+t*t*t*d[1])
def shape(marks,head,start,curves,rgb,alpha=1):
    pts=[start]; last=start
    for end,c1,c2 in curves:
        pts += [curve(last,c1,c2,end,i/12) for i in range(1,13)];last=end
    marks.append((head,0,rgb,alpha,pts))
def ellipse(marks,head,rect,rgb):
    x,y,w,h=rect
    pts=[(x+w/2+w/2*math.cos(i*math.tau/64),y+h/2+h/2*math.sin(i*math.tau/64)) for i in range(64)]
    marks.append((head,0,rgb,1,pts))
def rect(marks,head,x,y,w,h,rgb):marks.append((head,0,rgb,1,[(x,y),(x+w,y),(x+w,y+h),(x,y+h)]))
def stroke(marks,head,a,c,b,width,rgb,alpha):
    pts=[((1-t)**2*a[0]+2*(1-t)*t*c[0]+t*t*b[0],(1-t)**2*a[1]+2*(1-t)*t*c[1]+t*t*b[1]) for t in [i/16 for i in range(17)]]
    marks.append((head,width,rgb,alpha,pts))
def artwork(silver):
    m=[]
    if silver:
        ellipse(m,False,(-36,-81,72,130),MILK)
        for side in [-1,1]:
            stroke(m,False,(side*49,-41),(side*37,-44),(side*33,-35),3.5,DARK,.75)
            stroke(m,False,(side*49,-20),(side*39,-25),(side*35,-14),3.2,DARK,.75)
        # A gray plate on the face, over the white chest: it turns and nods with the face (like the eyes), so
        # when the cat lowers its head the chest's white stays below the mouth instead of showing on the face.
        # Its lower edge curves from under the eyes down to just below the nose.
        shape(m,True,(-100,-100),[
            ((100,-100),(-30,-100),(30,-100)),((100,10),(100,-70),(100,-15)),
            ((-100,10),(32,36),(-32,36)),((-100,-100),(-100,-15),(-100,-70))],SILVER)
    else:
        shape(m,False,(51,-73),[((29,-38),(23,-76),(21,-59)),((47,4),(35,-16),(20,4))],GINGER)
        # Its outer edge runs on past the body's side (the silhouette clips it), so no white shows between it and the outline.
        m[-1][4].extend([(60,4),(60,-73)])
        ellipse(m,False,(-59,-65,28,51),GINGER)
        # Skull-attached orange volume: its edges lie beyond the clipped cat silhouette.
        # The curved nape stays orange when the facial markings turn away.
        shape(m,2,(-100,-100),[
            ((100,-100),(-30,-100),(30,-100)),((100,14),(100,-70),(100,-15)),
            ((-100,14),(45,55),(-45,55)),((-100,-100),(-100,-15),(-100,-70))],GINGER)
    col=DARK if silver else 0xA57543;alpha=.86 if silver else .48
    shape(m,True,(-13,-33),[((-9,-16),(-17,-27),(-7,-23)),((-5,-30),(-11,-22),(-3,-26)),((-13,-33),(-7,-30),(-10,-32))],col,alpha)
    shape(m,True,(0,-34),[((-2,-22),(-5,-29),(3,-25)),((1,-12),(-5,-18),(0,-15)),((5,-24),(5,-18),(7,-20)),((2,-34),(2,-29),(6,-31))],col,alpha)
    shape(m,True,(14,-33),[((11,-18),(18,-27),(9,-23)),((7,-31),(13,-24),(6,-25))],col,alpha)
    for side in [-1,1]:
        shape(m,True,(side*22,-30),[((side*16,-15),(side*24,-23),(side*18,-17)),((side*18,-30),(side*18,-21),(side*20,-24))],col,alpha)
        stroke(m,True,(side*43,3),(side*35,8),(side*29,7),3.2 if silver else 2.1,col,alpha)
        stroke(m,True,(side*43,14),(side*36,16),(side*31,15),2.8 if silver else 1.8,col,alpha)
    # The Shorthair's face has no white: its white muzzle (from just under the eyes to the jaw) looked like a
    # face mask. The white chest still rises to just under the chin.
    if not silver:
        # The white muzzle becomes a rounded bib extending into the white chest.
        shape(m,True,(0,-24),[
            ((-9,7),(-5,-16),(-4,0)),((-29,20),(-15,13),(-25,14)),
            ((-33,30),(-34,23),(-32,26)),((-70,48),(-37,35),(-58,38)),
            ((70,48),(-30,70),(30,70)),((33,30),(58,38),(37,35)),
            ((29,20),(32,26),(34,23)),((9,7),(25,14),(15,13)),
            ((0,-24),(4,0),(5,-16))],MILK)
    # Body marks listed before the face marks lie under the head and don't show inside it (the Shorthair's white chest);
    # the ones listed after them lie over the head (the Orange & white's orange patches).
    return m if silver else [mark for mark in m if mark[0]] + [mark for mark in m if not mark[0]]

def n(v):
    s=f'{v:.5f}'.rstrip('0').rstrip('.')
    return '0' if s in ('-0','') else s

# ---- The built-in looks (since step 2): the Shorthair and the Orange & white as looks, fur + paint ----
# Body artwork goes onto the belly grid exactly (belly u, v = body units); face artwork is laid on the head ball's face
# map (a point at rest, inverted); lines become thin filled shapes; the coats' leg, ear and tail colors become paint.
# Paint is solid: the artwork's see-through marks become the solid color they make over the one color under them (the
# same pixels, edges too).
def hexa(rgb): return "#%06X" % rgb
def solid(rgb, a, under=None):
    if a >= 1: return hexa(rgb)
    assert under is not None, "a see-through mark needs the color under it"
    A = round(a * 255) / 255   # as the artwork's alpha was stored
    ch = lambda s: round(((rgb >> s) & 255) * A + ((under >> s) & 255) * (1 - A))
    return "#%02X%02X%02X" % (ch(16), ch(8), ch(0))
def belly_uv(x, y): return [round((x + 52) / 1.04, 2), round((y + 62) / 0.76, 2)]
SPAN = 1.7   # the face map's grid square, in its own units each way (docs/look-format.md)
OUTLINE_R = math.sqrt(2) / SPAN * 50   # grid distance from the face's middle to the head's outline seen from the front
def head_uv(x, y):
    """A point of the face artwork (head-local at rest, on the egg's front; past its outline: on the outline) → the
    head's face-map grid."""
    qx, qy = x / 47.5, y / (40 if y < 0 else 30)
    qz = math.sqrt(max(0.0, 1 - qx * qx - qy * qy))
    l = math.sqrt(qx * qx + qy * qy + qz * qz) or 1
    qx, qy, qz = qx / l, qy / l, qz / l
    k = math.sqrt(2 / (1 + qz))
    return [round(50 + qx * k / SPAN * 50, 2), round(50 + qy * k / SPAN * 50, 2)]
def past_rim(p, r=70):   # the grid point r from the face's middle in p's direction (past the map's rim: taken at the rim)
    a = math.atan2(p[1] - 50, p[0] - 50)
    return [round(50 + r * math.cos(a), 2), round(50 + r * math.sin(a), 2)]
def grid_of_unit(qx, qy, qz):   # a point of the unit ball (the egg normalised) → the face-map grid
    k = math.sqrt(2 / max(1e-12, 1 + qz))
    return [round(50 + qx * k / SPAN * 50, 2), round(50 + qy * k / SPAN * 50, 2)]
def unit_of_grid(p):
    X, Y = (p[0] / 50 - 1) * SPAN, (p[1] / 50 - 1) * SPAN
    r2 = X * X + Y * Y; s = math.sqrt(max(0.0, 1 - r2 / 4))
    return X * s, Y * s, 1 - r2 / 2
def along_latitude(p, step=math.radians(5)):
    """From grid point p sideways round the head at its height (latitude), away from the face, to past the rim."""
    qx, qy, qz = unit_of_grid(p)
    lat, lon = math.asin(max(-1, min(1, qy))), math.atan2(qx, qz)
    side = 1 if lon >= 0 else -1
    out, a = [], lon
    while abs(a) < math.radians(135):
        a += side * step
        out.append(grid_of_unit(math.cos(lat) * math.sin(a), math.sin(lat), math.cos(lat) * math.cos(a)))
    return out
def round_past_rim(p, q, through, r=70, step=math.radians(15)):
    """Points past the rim from p's direction round to q's, going the way that passes `through` (an angle): the map's rim
    between them, where a shape takes in everything up to the back of the head."""
    a0, a1 = math.atan2(p[1] - 50, p[0] - 50), math.atan2(q[1] - 50, q[0] - 50)
    sweep = (a1 - a0) % (2 * math.pi)
    if not ((through - a0) % (2 * math.pi) < sweep): sweep -= 2 * math.pi   # the other way round passes `through`
    n = max(1, math.ceil(abs(sweep) / step))
    return [[round(50 + r * math.cos(a0 + sweep * i / n), 2), round(50 + r * math.sin(a0 + sweep * i / n), 2)] for i in range(n + 1)]
def thick(points, width):
    left, right = [], []
    for i, (x, y) in enumerate(points):
        a = points[max(0, i - 1)]; b = points[min(len(points) - 1, i + 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]; L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L * width / 2, dx / L * width / 2
        left.append((x + nx, y + ny)); right.append((x - nx, y - ny))
    return left + right[::-1]
def thin(ring, step):
    out = [ring[0]]; acc = 0
    for i in range(1, len(ring)):
        acc += math.dist(ring[i], ring[i - 1])
        if acc >= step: out.append(ring[i]); acc = 0
    return out if len(out) >= 3 else ring
def clip_y(ring, ymax):
    out = []
    for i in range(len(ring)):
        a, b = ring[i - 1], ring[i]
        if (a[1] <= ymax) != (b[1] <= ymax):
            t = (ymax - a[1]) / (b[1] - a[1]); out.append((a[0] + (b[0] - a[0]) * t, ymax))
        if b[1] <= ymax: out.append(b)
    return out
def fills(marks, to_uv, step=3.0, under=None):
    return [{"fill": solid(rgb, a, under), "points": [to_uv(x, y) for x, y in thin(thick(pts, w) if w else pts, step)]} for head, w, rgb, a, pts in marks]
def quads(strokes, under=None):   # a nearly straight line as a thin quad
    out = []
    for head, w, rgb, a, pts in strokes:
        ring = thick([pts[0], pts[len(pts) // 2], pts[-1]], w)
        out.append({"fill": solid(rgb, a, under), "points": [head_uv(x, y) for x, y in ring]})
    return out
def bib_on_ball(ring, chin=29.5, spacing=4.5):
    """The Orange & white's white bib on the face map. It's cut just above the chin, and between the cut's two ends it
    goes round the underside of the head past the map's rim: it covers the whole underside of the head, as the bib did
    when it reached past the head. The points past the rim are marked: the ring's first is `start` (blaze_notch)."""
    cut = clip_y(ring, chin)
    ends = [i for i, (x, y) in enumerate(cut) if y == chin]
    assert len(ends) == 2 and ends[1] == ends[0] + 1, ends
    keep = set(ends)
    out, acc = [], 0.0
    for i, q in enumerate(cut):   # thin the outline (about a point every 4.5 units), keeping the cut's two ends
        acc += math.dist(q, cut[i - 1]) if i else 0
        if i in keep or i == 0 or acc >= spacing: out.append((i, q)); acc = 0
    uv = []
    for i, (x, y) in out:
        uv.append(head_uv(x, y))
        if i == ends[0]:
            e0 = uv[-1]
            e1 = head_uv(*cut[ends[1]])
            uv += round_past_rim(e0, e1, math.pi / 2)   # round the bottom of the head
    return uv

def inside(ring, u, v):
    hit = False
    for a in range(len(ring)):
        (au, av), (bu, bv) = ring[a], ring[a - 1]
        if (av > v) != (bv > v) and u < (bu - au) * (v - av) / (bv - av) + au: hit = not hit
    return hit
def crossing(p, q, a, b):   # where segment p→q crosses a→b: (t along p→q, u along a→b), or None
    d = (q[0] - p[0]) * (b[1] - a[1]) - (q[1] - p[1]) * (b[0] - a[0])
    if abs(d) < 1e-12: return None
    t = ((a[0] - p[0]) * (b[1] - a[1]) - (a[1] - p[1]) * (b[0] - a[0])) / d
    u = ((a[0] - p[0]) * (q[1] - p[1]) - (a[1] - p[1]) * (q[0] - p[0])) / d
    return (t, u) if 0 <= t < 1 and 0 <= u < 1 else None
def cut_out(ring, hole):
    """A stripe's ring with the part inside the blaze cut away (their outlines cross twice, if at all): the stripe ends
    where the white fur begins, as it looked when the white was painted over it."""
    xs = []
    for i in range(len(ring)):
        p, q = ring[i], ring[(i + 1) % len(ring)]
        for j in range(len(hole)):
            hit = crossing(p, q, hole[j], hole[(j + 1) % len(hole)])
            if hit: xs.append((i + hit[0], j + hit[1], [round(p[0] + (q[0] - p[0]) * hit[0], 2), round(p[1] + (q[1] - p[1]) * hit[0], 2)]))
    if not xs: return ring
    assert len(xs) == 2, len(xs)
    (s1, h1, x1), (s2, h2, x2) = sorted(xs)
    def walk(r, frm, to):   # the points strictly after position `frm` up to position `to`, forward round r
        end = int(to) if to > frm else int(to) + len(r)
        return [r[k % len(r)] for k in range(int(frm) + 1, end + 1)]
    def mid_in(path, r): return bool(path) and inside(r, *path[len(path) // 2])
    a, b = walk(ring, s1, s2), walk(ring, s2, s1)
    start, kept, finish = (x1, a, x2) if not mid_in(a, hole) else (x2, b, x1)
    hs, hf = (h1, h2) if start is x1 else (h2, h1)
    forward, backward = walk(hole, hf, hs), walk(hole, hs, hf)[::-1]   # round the blaze from `finish` back to `start`
    edge = forward if mid_in(forward, ring) else backward
    return [start] + kept + [finish] + edge
def blaze_notch(blaze):
    """The orange over the head with the blaze left out (it's fur): everything up to the map's rim over the top and the
    sides, and round the blaze. Where the blaze's edge reaches the head's lower outline as seen from the front, the
    orange goes straight out past the rim instead of following the outline down under the chin: along the outline it
    would leave a strip with no width, drawn as a faint line."""
    beyond = lambda p: math.dist(p, (50, 50)) > 60
    n = len(blaze)
    k = next(i for i in range(n) if beyond(blaze[i]) and not beyond(blaze[(i + 1) % n]))   # the last point past the rim
    path = []
    for i in range(1, n + 1):   # from one chin end round the blaze to the other
        p = blaze[(k + i) % n]
        if beyond(p): break
        path.append(p)
    if path[0][0] < path[-1][0]: path.reverse()   # from the right one
    low = lambda p: p[1] > 50 and math.dist(p, (50, 50)) >= OUTLINE_R - 0.05   # on the lower outline
    while len(path) > 2 and low(path[0]) and low(path[1]): path.pop(0)
    while len(path) > 2 and low(path[-1]) and low(path[-2]): path.pop()
    # Out sideways at the height where the blaze's edge leaves the outline (as the flat map's edges once ran), round past
    # the rim over the top, back in at the other side's height, then round the blaze.
    right, left = along_latitude(path[0]), along_latitude(path[-1])
    return right + round_past_rim(right[-1], left[-1], -math.pi / 2)[1:-1] + left[::-1] + path[::-1]

def islands(shapes):   # same-colored shapes as one shape: the first ring, the others as separate islands
    by = {}
    for s in shapes: by.setdefault(s["fill"], []).append(s["points"])
    return [{"fill": c, "points": rings[0], **({"holes": rings[1:]} if len(rings) > 1 else {})} for c, rings in by.items()]
def rect(u0, v0, u1, v1, rgb): return {"fill": hexa(rgb), "smooth": False, "points": [[u0, v0], [u1, v0], [u1, v1], [u0, v1]]}
ARMS = ["leftArmFront", "rightArmFront", "leftArmBack", "rightArmBack"]
HINDS = ["leftHindFront", "rightHindFront", "leftHindBack", "rightHindBack"]
SOCK, HIND_SOCK = 66, 72   # where the white sock starts on an arm and a hind leg (u), as today's cuffs
COLORS = {"outline": "#8B817199", "whiskers": "#8D8170AD", "pads": "#F5A3B5"}

def builtin_looks():
    looks = {}
    m = artwork(True)
    body = [x for x in m if not x[0]]
    face = [x for x in m if x[0] and x[2] != SILVER]   # the gray face plate is the fur itself
    # (the marks lie on the silver fur: the side stripes' ends reach a little onto the white chest)
    parts = {"head": islands(fills(face, head_uv, under=SILVER)),
             # the white chest, the side stripes, and the white tucked hind paws
             "belly": islands(fills(body, belly_uv, under=SILVER)) + [rect(14, 80, 36, 104, MILK), rect(64, 80, 86, 104, MILK)],
             "tail": [{**rect(48, -10, 53, 110, 0x55595A), "fill": solid(0x55595A, .5, SILVER), "holes": [rect(76, -10, 81, 110, 0)["points"]]}]}
    parts.update({p: [rect(SOCK, -15, 115, 115, MILK)] for p in ARMS}); parts.update({p: [rect(HIND_SOCK, -15, 115, 115, MILK)] for p in HINDS})
    # A nose and mouth of their own (the user, 12-25): rose and dark gray on the Shorthair, pink and brown on the
    # Orange & white. A look on these cats can recolor them.
    looks["shorthair"] = {"whiskuLook": 1, "name": "American Shorthair", "base": "black",
                          "colors": {"fur": hexa(SILVER), **COLORS, "nose": "#C97C7C", "mouth": "#5C5F66"}, "parts": parts}
    m = artwork(False)
    body = [x for x in m if not x[0]]
    face = [x for x in m if x[0] is True and x[2] != MILK]
    bib = [x for x in m if x[0] is True and x[2] == MILK][0]
    # Every white part is fur (the user, 12-20): the face's white blaze, down past the chin, is left out of the orange.
    blaze = bib_on_ball(bib[4], spacing=2.5)
    stripes = islands(fills([x for x in face if not x[1]], head_uv, under=GINGER) + quads([x for x in face if x[1]], under=GINGER))
    for sh in stripes:
        sh["points"] = cut_out(sh["points"], blaze)
        if "holes" in sh: sh["holes"] = [cut_out(r, blaze) for r in sh["holes"]]
    parts = {"belly": fills(body, belly_uv),
             # orange over the head but the blaze (straight edges, close together), then the face stripes
             "head": [{"fill": hexa(GINGER), "smooth": False, "points": blaze_notch(blaze)}] + stripes,
             "leftEar": [rect(-5, -5, 105, 115, GINGER)], "rightEar": [rect(-5, -5, 105, 115, GINGER)],
             "tail": [rect(-2, -10, 102, 110, GINGER), {**rect(48, -10, 53, 110, 0), "fill": solid(0xA57543, .5, GINGER), "holes": [rect(76, -10, 81, 110, 0)["points"]]}]}
    parts.update({p: [rect(-5, -15, SOCK, 115, GINGER)] for p in ARMS}); parts.update({p: [rect(-5, -15, HIND_SOCK, 115, GINGER)] for p in HINDS})
    looks["orangeWhite"] = {"whiskuLook": 1, "name": "Orange & white", "base": "black",
                            "colors": {"fur": hexa(MILK), **COLORS, "nose": "#E8A0A8", "mouth": "#7A5A50"}, "parts": parts}
    return looks

def default_looks():
    """shared/default-looks/*.whiskulook (made in the look editor), sorted by name: (name, the file's text)."""
    out = []
    for path in sorted((ROOT/'shared/default-looks').glob('*.whiskulook')):
        text = path.read_text(encoding='utf-8').strip()
        json.loads(text)   # must be JSON (the apps check it fully)
        out.append((path.stem, text))
    return out

def look_outputs(web=None):
    looks = builtin_looks()
    compact = {k: json.dumps(v, separators=(",", ":"), ensure_ascii=False) for k, v in looks.items()}
    out = {ROOT/f'shared/looks/{k}.whiskulook': json.dumps({"_": "Generated by scripts/generate-coat-patterns.py; edit the artwork there.", **v}, indent=1, ensure_ascii=False) + "\n"
           for k, v in looks.items()}
    swift = ('// Generated by scripts/generate-coat-patterns.py from the canonical coat artwork; edit it there.\n'
             '/// The built-in Shorthair and Orange & white cats as looks (fur + paint); the same files as shared/looks/.\n'
             'enum BuiltinLooks {\n')
    for k, text in compact.items():   # ## delimiters: the JSON has "# in its colors
        assert '"##' not in text
        swift += f'    static let {k} = ##"{text}"##\n'
    extras = default_looks()
    swift += ('    /// Looks that come with Whisku besides the four cats (shared/default-looks/, as they are), by name: saved into\n'
              '    /// the looks folder once.\n    static let extras: [(name: String, text: String)] = [\n')
    for name, text in extras:
        assert '"##' not in text
        swift += f'        ("{name}", ##"{text}"##),\n'
    swift += '    ]\n}\n'
    cpp = ('// Generated by scripts/generate-coat-patterns.py from the canonical coat artwork; edit it there.\n'
           '// The built-in Shorthair and Orange & white cats as looks (fur + paint); the same files as shared/looks/.\n#pragma once\n'
           'namespace builtin_looks {\n')
    for k, text in compact.items(): cpp += f'inline const char {k}[] = R"look({text})look";\n'
    cpp += ('// Looks that come with Whisku besides the four cats (shared/default-looks/, as they are), by name: saved into the\n'
            '// looks folder once.\nstruct Extra { const char* name; const char* text; };   // name: UTF-8\ninline const Extra extras[] = {\n')
    for name, text in extras:
        assert ')look"' not in text
        cpp += f'    {{ "{name}", R"look({text})look" }},\n'
    cpp += '};\n}  // namespace builtin_looks\n'
    out[ROOT/'Sources/BuiltinLooks.swift'] = swift
    out[ROOT/'shared/BuiltinLooks.hpp'] = cpp
    if web:
        js = ('// Generated by the app repo\'s scripts/generate-coat-patterns.py from the canonical coat artwork; edit it there.\n'
              '// The built-in Shorthair and Orange & white cats as looks (fur + paint), and Huahua, as in the apps.\n'
              'export const BUILTIN_LOOKS = {\n' + ''.join(f'  {k}: {text},\n' for k, text in [*compact.items(), ('huahua', dict(extras)['Huahua'])]) + '};\n')
        out[Path(web)/'assets/cat/builtinlooks.js'] = js
    return out

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--check',action='store_true')
    p.add_argument('--web',help="the website's folder: also write (or check) its assets/cat/builtinlooks.js")
    args=p.parse_args()
    for path,text in look_outputs(args.web).items():
        path.parent.mkdir(parents=True,exist_ok=True)
        if args.check:
            if not path.exists() or path.read_text()!=text:raise SystemExit(f'Generated artwork is stale: {path}')
        else:path.write_text(text)
    print('Shared coat artwork is consistent' if args.check else 'Generated the built-in looks')
