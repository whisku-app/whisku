#!/usr/bin/env python3
"""Writes the look test files in this folder and expected.txt.

Both apps check every file with `--look-selftest tests/looks` (CI), so the Mac and Windows readers stay the
same. Run this after changing a case:  python3 tests/looks/make-fixtures.py
expected.txt lines: <file> <ok|bad|warn> <codes, comma-separated, or ->
  ok   = loads with no errors and no warnings (notes are fine)
  bad  = refused; its error codes are exactly the listed ones
  warn = loads; its warning codes are exactly the listed ones
"""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
cases = []   # (file name, kind, codes, bytes)

# ---------------------------------------------------------------- the apps' counting rules (docs/look-format.md)
REST = {"head": (166, 93), "belly": (104, 76), "back": (104, 76), "leftEar": (28, 45), "rightEar": (28, 45),
        "tail": (70, 11)}          # every other part (legs): (60, 16)
SURFACE, EAR = {"head", "belly", "back"}, {"leftEar", "rightEar"}
# Drawn points per part (docs/look-format.md "Limits"): head, belly and back; ears; legs and the tail.
SURFACE_MAX, EAR_MAX, BENDING_MAX = 500, 60, 150
HEAD_MAX = 1000    # the head: a fill counts its corners, a line its drawn points 12 times, each shape 15 more
HEAD_LENGTH = 750  # and its outline: every edge in 5-unit pieces (drawn points), fills and lines
SHAPE_POINTS = 7   # each shape counts this many more (each one costs a fill or a line)
HEAD_SHAPE_POINTS, HEAD_STROKE_WEIGHT = 15, 12


def rest(part):
    return REST.get(part, (60, 16))


def centi(x):
    y = abs(x * 100)
    r = math.floor(y)
    if y - r >= 0.5:   # half away from zero (floor(y + 0.5) would round 0.49999999999999994 up)
        r += 1
    return int(r) * (1 if x >= 0 else -1)


def pieces(du, dv, size, step=30000):
    d = (du * size[0]) ** 2 + (dv * size[1]) ** 2
    k = 1
    while (step * k) ** 2 < d:
        k += 1
    return k


def head_ball_point(u, v):
    # The head ball (docs/look-format.md): 47.5 to each side, 40 up, 30 down, 29.6 deep; u round it ±100°, v from 75° up.
    u = min(100.0, max(0.0, u)); v = min(100.0, max(0.0, v))
    th = (u / 100 - 0.5) * 2 * 100 * math.pi / 180
    ph = (-75 + v / 100 * (90 - -75)) * math.pi / 180
    return (47.5 * math.sin(th) * math.cos(ph), (40 if ph < 0 else 30) * math.sin(ph), 29.6 * math.cos(th) * math.cos(ph))


def head_pieces(p, q):
    # A head edge: its length on the ball, from 1-unit steps of the flat map; pieces of at most 5 cat units.
    pu, pv, qu, qv = centi(p[0]), centi(p[1]), centi(q[0]), centi(q[1])
    m = pieces(qu - pu, qv - pv, rest("head"), 10000)
    length, a = 0.0, head_ball_point(pu / 100, pv / 100)
    for j in range(1, m + 1):
        b = head_ball_point((pu + (qu - pu) * j / m) / 100, (pv + (qv - pv) * j / m) / 100)
        length += math.sqrt((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2 + (b[2] - a[2]) ** 2)
        a = b
    return max(1, math.ceil(length / 5 - 1e-9))


def whole_fill(shape, part):
    # On the head, a leg or the tail: a 4-cornered rectangle (no holes) covering the whole 0–100 grid counts 4.
    if "fill" not in shape or part in SURFACE and part != "head" or part in EAR or shape.get("holes") or len(shape["points"]) != 4:
        return False
    us = sorted({centi(p[0]) for p in shape["points"]}); vs = sorted({centi(p[1]) for p in shape["points"]})
    corners = {(centi(p[0]), centi(p[1])) for p in shape["points"]}
    pts = shape["points"]   # corners in order round the rectangle (not a bow tie)
    in_order = all(centi(a[0]) == centi(b[0]) or centi(a[1]) == centi(b[1]) for a, b in zip(pts, pts[1:] + pts[:1]))
    return (len(us) == 2 and len(vs) == 2 and len(corners) == 4 and in_order
            and us[0] <= 0 and us[1] >= 10000 and vs[0] <= 0 and vs[1] >= 10000)


def ring_points(ring, closed, split, size, head=False):
    n = len(ring)
    if not split or n < 2:
        return n
    total = sum(head_pieces(ring[i], ring[(i + 1) % n]) if head else
                pieces(centi(ring[(i + 1) % n][0]) - centi(ring[i][0]), centi(ring[(i + 1) % n][1]) - centi(ring[i][1]), size)
                for i in range(n if closed else n - 1))
    return total + (0 if closed else 1)


def drawn(shape, part):
    # Head paint wraps around the head, so its edges are cut like a leg's (by their length on the head ball); belly,
    # back and ears keep straight edges whole. A whole-part fill counts its 4 points.
    if whole_fill(shape, part):
        return 4
    split = shape.get("smooth", True) or part == "head" or (part not in SURFACE and part not in EAR) or "stroke" in shape
    fill = "fill" in shape
    head = part == "head"
    return (ring_points(shape["points"], fill, split, rest(part), head)
            + sum(ring_points(h, True, split, rest(part), head) for h in shape.get("holes", [])))


STROKE_WEIGHT = 6   # a stroke's drawn points count 6 times toward the part's limit


def cost(shape, part):
    if part == "head":
        if "stroke" in shape:
            return drawn(shape, part) * HEAD_STROKE_WEIGHT + HEAD_SHAPE_POINTS
        corners = 4 if whole_fill(shape, part) else len(shape["points"]) + sum(len(h) for h in shape.get("holes", []))
        return corners + HEAD_SHAPE_POINTS
    return drawn(shape, part) * (STROKE_WEIGHT if "stroke" in shape else 1) + SHAPE_POINTS


def double_area(ring):
    n = len(ring)
    return abs(sum(centi(ring[i][0]) * centi(ring[(i + 1) % n][1]) - centi(ring[(i + 1) % n][0]) * centi(ring[i][1])
                   for i in range(n)))


def part_area2(shapes):
    return sum(double_area(s["points"]) + sum(double_area(h) for h in s.get("holes", [])) for s in shapes if "fill" in s)


def add(name, kind, codes, content):
    data = content if isinstance(content, bytes) else content.encode("utf-8")
    cases.append((name, kind, codes, data))


def look(**extra):
    d = {"whiskuLook": 1, "name": "Test", "base": "black"}
    d.update(extra)
    return d


def js(d, pretty=False):
    return json.dumps(d, ensure_ascii=False, indent=2 if pretty else None, separators=None if pretty else (",", ":"))


def head(*shapes):
    return look(parts={"head": list(shapes)})


TRI = [[10, 10], [20, 10], [15, 20]]
FILL = {"fill": "#F4F1EA", "points": TRI}
SOCK = [[74, -20], [120, -20], [120, 120], [74, 120]]

# ---------------------------------------------------------------- loads
add("ok-mochi.whiskulook", "ok", "-", js({
    "whiskuLook": 1,
    "name": "Mochi",
    "base": "black",
    "colors": {"nose": "#E8A0A8", "pads": "#E8A0A8"},
    "parts": {
        "head": [{"fill": "#F4F1EA", "points": [[43, 83], [57, 83], [60, 92], [50, 100], [40, 92]]}],
        "belly": [{"fill": "#F4F1EA",
                   "points": [[42, 38], [55, 32], [64, 44], [66, 67], [60, 88], [48, 94], [38, 81], [37, 57]],
                   "holes": [[[50, 60], [54, 62], [52, 66]]]}],
        "rightArmFront": [{"fill": "#F4F1EA", "smooth": False, "points": SOCK}],
        "rightArmBack": [{"fill": "#F4F1EA", "smooth": False, "points": SOCK}],
        "rightHindFront": [{"fill": "#F4F1EA", "smooth": False, "points": [[85, -20], [120, -20], [120, 120], [85, 120]]}],
        "tail": [{"fill": "#F4F1EA", "smooth": False, "points": [[84, -20], [120, -20], [120, 120], [84, 120]]},
                 {"stroke": "#2A2522", "width": 1.5, "points": [[30, 20], [30, 80]]}],
    },
}, pretty=True))
add("ok-minimal.whiskulook", "ok", "-", js({"whiskuLook": 1, "name": "Plain", "base": "siamese"}))


def grid_test(base):
    """Red at each part's (0, 0) corner, blue at (100, 100), a green line along the legs and tail: shows where every
    grid sits and which way it runs (also drawn by CI as a preview picture on Windows)."""
    def rect(u0, u1, v0, v1, c):
        return {"fill": c, "smooth": False, "points": [[u0, v0], [u1, v0], [u1, v1], [u0, v1]]}
    parts = {p: [rect(0, 50, 0, 50, "#E53935"), rect(50, 100, 50, 100, "#1E88E5")]
             for p in ["head", "belly", "leftEar", "rightEar"]}
    for p in ["leftArmFront", "rightArmFront", "leftArmBack", "rightArmBack", "leftHindFront", "rightHindFront", "tail"]:
        parts[p] = [rect(0, 50, 0, 50, "#E53935"), rect(50, 100, 50, 100, "#1E88E5"),
                    rect(0, 80 if p == "tail" else 100, 46, 54, "#43A047")]
    return {"whiskuLook": 1, "name": "Grid test", "base": base, "parts": parts}


add("ok-grid-test.whiskulook", "ok", "-", js(grid_test("black"), pretty=True))
add("ok-colors-siamese.whiskulook", "ok", "-", js({
    "whiskuLook": 1, "name": "Colors test", "base": "siamese",
    "colors": {"fur": "#5B4A3F", "nose": "#E8A0A8", "mouth": "#3A2A24", "whiskers": "#FFFFFF", "outline": "#F2C14E",
               "pads": "#7FD1B9", "eyes": "#7E57C2"},
    "parts": {"head": [{"fill": "#F4F1EA", "points": [[43, 83], [57, 83], [60, 92], [50, 100], [40, 92]]}],
              "rightArmBack": [{"fill": "#F4F1EA", "smooth": False, "points": [[74, -20], [120, -20], [120, 120], [74, 120]]}],
              "tail": [{"fill": "#F4F1EA", "smooth": False, "points": [[84, -20], [120, -20], [120, 120], [84, 120]]}]},
}, pretty=True))
# Classic black in Blank's own colors: white, with gray whiskers, leg lines and body outline. Draws the same as the
# empty Blank look below.
add("ok-colors-blank.whiskulook", "ok", "-", js({
    "whiskuLook": 1, "name": "Blank", "base": "black",
    "colors": {"fur": "#FFFFFF", "whiskers": "#8A8F96", "outline": "#B4B9BF", "bodyOutline": "#9AA0A6"},
}, pretty=True))
# Fur on a patterned coat: also the pattern's fur-colored head (and the orange-and-white cat's white blaze).
add("ok-colors-shorthair-fur.whiskulook", "ok", "-", js({
    "whiskuLook": 1, "name": "Lavender tabby", "base": "shorthair", "colors": {"fur": "#B5B3E0"},
}, pretty=True))
# The blank base: its own colors with none set, and two of them replaced by the look's.
add("ok-base-blank.whiskulook", "ok", "-", js({"whiskuLook": 1, "name": "Blank", "base": "blank"}, pretty=True))
add("ok-base-blank-colors.whiskulook", "ok", "-", js({
    "whiskuLook": 1, "name": "Pink blank", "base": "blank", "colors": {"fur": "#F5C6D0", "bodyOutline": "#7A5560"},
    "parts": {"belly": [{"fill": "#FFFFFF", "points": [[50, 30], [68, 60], [50, 90], [32, 60]]}]},
}, pretty=True))
parts_all = ["head", "leftEar", "rightEar", "belly", "back", "leftArmFront", "leftArmBack", "rightArmFront",
             "rightArmBack", "leftHindFront", "leftHindBack", "rightHindFront", "rightHindBack", "tail"]
add("ok-everything.whiskulook", "ok", "-", js({
    "_comment": "keys starting with _ are comments",
    "whiskuLook": 1,
    "name": "Evéry 猫 \U0001F431",
    "base": "orangeWhite",
    "colors": {"fur": "#aabbcc", "nose": "#AABBCC80", "mouth": "#000000", "whiskers": "#FFFFFF",
               "outline": "#123456", "bodyOutline": "#65432180", "pads": "#FFC0CB", "eyes": "#33AA33", "_note": "ignored"},
    "parts": {p: [{"fill": "#80808080", "points": [[150, 150], [140, 150], [150, 140]], "smooth": False, "_why": "test"},
                  {"stroke": "#000000", "width": 12, "points": [[-50, -50], [-48, -48]], "smooth": True}]
              for p in parts_all},
    "shape": {"earSize": 1.2, "anything": ["is", "ignored"]},
}, pretty=True))
add("ok-bom.whiskulook", "ok", "-", b"\xef\xbb\xbf" + js(look()).encode())
add("ok-name-cleaned.whiskulook", "ok", "-", js(look(name="  ‮Mochi\u0007　 ")))
add("ok-name-40.whiskulook", "ok", "-", js(look(name="猫" * 39 + "\U0001F431")))
add("ok-escapes.whiskulook", "ok", "-",
    '{"whiskuLook":1,"name":"\\u732b \\ud83d\\udc31 \\"Q\\" \\\\ \\/","base":"shorthair","parts":{}}')
add("ok-comment-combining-mark.whiskulook", "ok", "-",
    js(look(colors={"_\u0301x": 1}, parts={"_\u200dy": 2, "head": [{"fill": "#000000", "points": TRI, "_\ufe0f": 3}]},
            **{"_\u0301z": 4})))   # "_" plus a combining mark, a joiner or a variation selector: still comments
add("ok-numbers.whiskulook", "ok", "-",
    '{"whiskuLook":1.0e0,"name":"N","base":"black","parts":{"head":[{"fill":"#000000",'
    '"points":[[-50,150],[-0.0,1E2],[0.5e-3,-5E+1]]}]}}')


def poly(n, cx=50.0, cy=50.0, r=10.0, smooth=False):
    pts = [[round(cx + r * math.cos(2 * math.pi * i / n), 2), round(cy + r * math.sin(2 * math.pi * i / n), 2)]
           for i in range(n)]
    return {"fill": "#000000", "smooth": smooth, "points": pts}


def rect(u0, u1, v0, v1):
    return {"fill": "#000000", "smooth": False, "points": [[u0, v0], [u1, v0], [u1, v1], [u0, v1]]}


TINY_TRI = {"fill": "#000000", "smooth": False, "points": [[1, 1], [2, 1], [1, 2]]}                 # 3 on any part
TINY_QUAD = rect(1, 2, 1, 2)                                                                       # 4 on any part
TINY_PENTA = {"fill": "#000000", "smooth": False, "points": [[1, 1], [2, 1], [2.5, 1.5], [2, 2], [1, 2]]}  # 5


def comb(teeth, u0=4, u1=96, v0=8, v1=92):
    """One fill inside the head map with `teeth` teeth hanging down: long edges on a single shape."""
    w = (u1 - u0) / (2 * teeth)
    pts = [[u0, v0], [u1, v0]]
    for t in range(teeth):
        x = u1 - 2 * t * w
        pts += [[x, v1], [x - w, v1], [x - w, v0 + 6]]
    pts[-1] = [u0, v1]   # the last tooth ends at the left edge
    return {"fill": "#000000", "smooth": False, "points": pts}


def bending_fills(part, target, max_shapes=6):
    """Straight fills drawn with exactly `target` points where every edge is cut (legs, the tail, the head). On the head
    they stay inside the map (edges past it count almost nothing: they're measured on the head ball): a comb with as
    many teeth as fit, then strips; on legs and the tail, thin strips (their area stays under the limit)."""
    head = part == "head"
    u0, u1 = (0, 100) if head else (-50, 150)
    h = 20 if head else 10
    shapes, left, v = [], target, (10 if head else -40)
    if head:
        teeth = 0
        while cost(comb(teeth + 1), part) <= target - 60:
            teeth += 1
        if teeth:
            shapes.append(comb(teeth))
            left -= cost(shapes[-1], part)
    while left - cost(rect(u0, u1, v, v + h), part) >= (12 if head else 1) and v + h <= (100 if head else 150):
        shapes.append(rect(u0, u1, v, v + h))
        left -= cost(shapes[-1], part)
        v += h + 5
    for extra in ([], [TINY_TRI], [TINY_QUAD], [TINY_PENTA]):
        need = left - sum(cost(x, part) for x in extra)
        if need == 0:
            return shapes + extra
        for c in range(1, 20001):
            r = rect(u0, u0 + c / 100, v, v + h)
            if cost(r, part) == need:
                out = shapes + [r] + extra
                assert len(out) <= max_shapes, (part, target, len(out))
                return out
    raise ValueError((part, target))


def head_fills(target):
    """Fills on the head at exactly `target` points: a comb whose teeth hang across the face (hundreds of long edges: an
    outline far past HEAD_LENGTH on few corners), then a small polygon for the rest."""
    teeth = 0
    while cost(comb(teeth + 1), "head") <= target - 3 - HEAD_SHAPE_POINTS:
        teeth += 1
    shapes = [comb(teeth)]
    left = target - cost(shapes[0], "head")
    if left:
        assert left >= 3 + HEAD_SHAPE_POINTS, left
        shapes.append(poly(left - HEAD_SHAPE_POINTS, 70, 40, 3))
    return shapes


def head_length(shapes):
    return sum(drawn(x, "head") for x in shapes)


def head_points_fills(target, base_length=0):
    """Fills on the head counting exactly `target` points with a short outline (within HEAD_LENGTH with `base_length`
    already used): k tiny triangles (3 corners, 3 pieces each) and one round polygon of tiny edges for the rest."""
    tri = lambda i: {"fill": "#000000", "smooth": False, "points": [[10 + 2 * (i % 20), 10 + 2 * (i // 20)], [11 + 2 * (i % 20), 10 + 2 * (i // 20)], [10 + 2 * (i % 20), 11 + 2 * (i // 20)]]}
    for k in range(0, 60):
        n = target - 18 * k - HEAD_SHAPE_POINTS
        if n < 3:
            break
        shapes = [tri(i) for i in range(k)] + [poly(n, 60, 60, 12)]
        if base_length + head_length(shapes) <= HEAD_LENGTH:
            assert sum(cost(x, "head") for x in shapes) == target
            return shapes
    raise ValueError(target)


def head_length_fills(target):
    """Fills on the head whose outline is exactly `target` pieces long (well within the points): a comb, then a strip
    across the middle of the face whose width makes up the rest (and a tiny shape when that's odd)."""
    teeth = 0
    while head_length([comb(teeth + 1)]) <= target - 5:
        teeth += 1
    strips = [(c, head_length([rect(2, 2 + c / 100, 50, 53)])) for c in range(25, 9701, 25)]
    for t in range(teeth, max(-1, teeth - 4), -1):
        base = [comb(t)] if t else []
        for extra in ([], [TINY_TRI], [TINY_QUAD], [TINY_PENTA]):
            need = target - head_length(base) - head_length(extra)
            for c, got in strips:
                if got == need:
                    return base + [rect(2, 2 + c / 100, 50, 53)] + extra
    raise ValueError(target)


def stroke_drawn(part, d, v=50):
    """A straight stroke along u drawn with exactly d points on any part (it counts 6d): back and forth in passes 5
    apart when one pass isn't enough, the last one as long as needed."""
    for n in range(0, 21):
        base = []
        for i in range(n):
            y = v + 5 * i
            base += [[-50, y], [150, y]] if i % 2 == 0 else [[150, y], [-50, y]]
        y, start, sign = v + 5 * n, (-50 if n % 2 == 0 else 150), (1 if n % 2 == 0 else -1)
        for c in range(1, 20001):
            sh = {"stroke": "#000000", "width": 12, "smooth": False, "points": base + [[start, y], [start + sign * c / 100, y]]}
            got = drawn(sh, part)
            if got == d:
                return sh
            if got > d:
                break
    raise ValueError((part, d))


def smooth_shapes(part, target):
    """A smooth 12-point blob plus a straight fill (not cut on surfaces and ears): exactly `target` points."""
    blob = poly(12, 50, 50, 20 if part in SURFACE else 6, smooth=True)
    return [blob, poly(target - cost(blob, part) - SHAPE_POINTS, 30, 30, 5)]


def check_part(part, shapes, points):
    got = sum(cost(x, part) for x in shapes)
    assert got == points, (part, got, points)


AREA2_LIMIT = 15000 * 2 * 10000


def at_limits():
    head = head_points_fills(HEAD_MAX)
    check_part("head", head, HEAD_MAX)
    assert head_length(head) <= HEAD_LENGTH
    ear = [poly(13, r=8), poly(13, r=5), poly(13, r=3)]   # 3 × (13 + 7)
    check_part("leftEar", ear, EAR_MAX)
    tail = bending_fills("tail", BENDING_MAX)
    check_part("tail", tail, BENDING_MAX)
    leg = bending_fills("leftArmFront", BENDING_MAX)
    check_part("leftArmFront", leg, BENDING_MAX)
    striped = [stroke_drawn("rightArmBack", 22), TINY_QUAD]   # 132 + 7 + 4 + 7
    check_part("rightArmBack", striped, BENDING_MAX)
    belly = smooth_shapes("belly", SURFACE_MAX)
    check_part("belly", belly, SURFACE_MAX)
    parts = {"head": head, "leftEar": ear, "rightEar": ear, "tail": tail, "leftArmFront": leg,
             "rightArmBack": striped, "belly": belly}
    for name, shapes in parts.items():
        assert part_area2(shapes) <= AREA2_LIMIT, name
    return look(parts=parts)


add("ok-at-limits.whiskulook", "ok", "-", js(at_limits()))

# ---------------------------------------------------------------- refused: the file and JSON
add("bad-json-trailing-comma.whiskulook", "bad", "json", '{"whiskuLook":1,"name":"T","base":"black",}')
add("bad-json-duplicate-key.whiskulook", "bad", "json", '{"whiskuLook":1,"name":"A","name":"B","base":"black"}')
add("bad-json-duplicate-escaped-key.whiskulook", "bad", "json",
    '{"whiskuLook":1,"name":"A","n\\u0061me":"B","base":"black"}')
add("bad-json-nan.whiskulook", "bad", "json", '{"whiskuLook":NaN,"name":"T","base":"black"}')
add("bad-json-infinity.whiskulook", "bad", "json", '{"whiskuLook":1,"name":"T","base":"black","x":-Infinity}')
add("bad-json-comment.whiskulook", "bad", "json", '{"whiskuLook":1, // one\n"name":"T","base":"black"}')
add("bad-json-single-quotes.whiskulook", "bad", "json", "{'whiskuLook':1,'name':'T','base':'black'}")
add("bad-json-leading-zero.whiskulook", "bad", "json", '{"whiskuLook":01,"name":"T","base":"black"}')
add("bad-json-plus-number.whiskulook", "bad", "json", '{"whiskuLook":+1,"name":"T","base":"black"}')
add("bad-json-bare-dot.whiskulook", "bad", "json", '{"whiskuLook":1.,"name":"T","base":"black"}')
add("bad-json-hex.whiskulook", "bad", "json", '{"whiskuLook":0x1,"name":"T","base":"black"}')
add("bad-json-deep.whiskulook", "bad", "json",
    '{"whiskuLook":1,"name":"T","base":"black","_deep":' + "[" * 16 + "]" * 16 + "}")
add("bad-json-lone-surrogate.whiskulook", "bad", "json", '{"whiskuLook":1,"name":"\\ud800","base":"black"}')
add("bad-json-lone-low-surrogate.whiskulook", "bad", "json", '{"whiskuLook":1,"name":"\\udc00x","base":"black"}')
add("bad-json-bad-escape.whiskulook", "bad", "json", '{"whiskuLook":1,"name":"\\q","base":"black"}')
add("bad-json-control-char.whiskulook", "bad", "json", '{"whiskuLook":1,"name":"a\tb","base":"black"}')
add("bad-json-unterminated.whiskulook", "bad", "json", '{"whiskuLook":1,"name":"T')
add("bad-json-not-object.whiskulook", "bad", "json", '[{"whiskuLook":1,"name":"T","base":"black"}]')
add("bad-json-empty.whiskulook", "bad", "json", "")
add("bad-json-only-spaces.whiskulook", "bad", "json", "  \n ")
add("bad-json-extra.whiskulook", "bad", "json", js(look()) + js(look()))
add("bad-json-true-typo.whiskulook", "bad", "json",
    '{"whiskuLook":1,"name":"T","base":"black","parts":{"head":[{"fill":"#000000","points":[[1,1],[2,2],[3,1]],"smooth":tru}]}}')
add("bad-utf8-byte.whiskulook", "bad", "utf8", b'{"whiskuLook":1,"name":"T\xff","base":"black"}')
add("bad-utf8-overlong.whiskulook", "bad", "utf8", b'{"whiskuLook":1,"name":"\xc0\xaf","base":"black"}')
add("bad-utf8-surrogate.whiskulook", "bad", "utf8", b'{"whiskuLook":1,"name":"\xed\xa0\x80","base":"black"}')
add("bad-utf8-cut.whiskulook", "bad", "utf8", b'{"whiskuLook":1,"name":"T","base":"black"}\xe7\x8c')
add("bad-utf8-too-high.whiskulook", "bad", "utf8", b'{"whiskuLook":1,"name":"\xf4\x90\x80\x80","base":"black"}')

# ---------------------------------------------------------------- refused: top level
add("bad-version-missing.whiskulook", "bad", "version-missing", js({"name": "T", "base": "black"}))
add("bad-version-newer.whiskulook", "bad", "version-newer",
    js({"whiskuLook": 2, "name": "", "base": "tiger", "parts": {"head": "anything"}}))
add("bad-version-string.whiskulook", "bad", "type", js(look(whiskuLook="1")))
add("bad-version-fraction.whiskulook", "bad", "type", js(look(whiskuLook=1.5)))
add("bad-version-zero.whiskulook", "bad", "type", js(look(whiskuLook=0)))
add("bad-name-missing.whiskulook", "bad", "name", js({"whiskuLook": 1, "base": "black"}))
add("bad-name-empty.whiskulook", "bad", "name", js(look(name=" ‮⁦  ")))
add("bad-name-41.whiskulook", "bad", "name", js(look(name="猫" * 40 + "x")))
add("bad-name-number.whiskulook", "bad", "type", js(look(name=5)))
add("bad-base-unknown.whiskulook", "bad", "base", js(look(base="tiger")))
add("bad-base-case.whiskulook", "bad", "base", js(look(base="Black")))
add("bad-base-missing.whiskulook", "bad", "base", js({"whiskuLook": 1, "name": "T"}))
add("bad-base-null.whiskulook", "bad", "type", js(look(base=None)))
add("bad-colors-list.whiskulook", "bad", "type", js(look(colors=["#000000"])))
add("bad-color-word.whiskulook", "bad", "color", js(look(colors={"nose": "pink"})))
add("bad-color-short.whiskulook", "bad", "color", js(look(colors={"nose": "#FFF"})))
add("bad-color-no-hash.whiskulook", "bad", "color", js(look(colors={"nose": "FFFFFF"})))
add("bad-color-not-hex.whiskulook", "bad", "color", js(look(colors={"nose": "#GGGGGG"})))
add("bad-color-number.whiskulook", "bad", "type", js(look(colors={"fur": 123})))
add("bad-parts-list.whiskulook", "bad", "type", js(look(parts=[])))

# ---------------------------------------------------------------- refused: shapes
add("bad-part-object.whiskulook", "bad", "type", js(look(parts={"head": {}})))
add("bad-shape-number.whiskulook", "bad", "type", js(head(1)))
add("bad-shape-both.whiskulook", "bad", "shape-kind", js(head({"fill": "#000000", "stroke": "#000000", "width": 1, "points": TRI})))
add("bad-shape-neither.whiskulook", "bad", "shape-kind", js(head({"points": TRI})))
add("bad-fill-color.whiskulook", "bad", "color", js(head({"fill": "#12345", "points": TRI})))
add("bad-stroke-color-type.whiskulook", "bad", "type", js(head({"stroke": True, "width": 1, "points": TRI})))
add("bad-points-missing.whiskulook", "bad", "points", js(head({"fill": "#000000"})))
add("bad-points-string.whiskulook", "bad", "type", js(head({"fill": "#000000", "points": "1,2 3,4 5,6"})))
add("bad-points-two-for-fill.whiskulook", "bad", "points", js(head({"fill": "#000000", "points": [[1, 1], [2, 2]]})))
add("bad-points-one-for-stroke.whiskulook", "bad", "points", js(head({"stroke": "#000000", "width": 1, "points": [[1, 1]]})))
add("bad-point-three-numbers.whiskulook", "bad", "points", js(head({"fill": "#000000", "points": [[1, 1, 1], [2, 2], [3, 1]]})))
add("bad-point-string.whiskulook", "bad", "points", js(head({"fill": "#000000", "points": [["1", 1], [2, 2], [3, 1]]})))
add("bad-point-object.whiskulook", "bad", "points", js(head({"fill": "#000000", "points": [{"u": 1, "v": 1}, [2, 2], [3, 1]]})))
add("bad-number-high.whiskulook", "bad", "number", js(head({"fill": "#000000", "points": [[180, 1], [2, 2], [3, 1]]})))
add("bad-number-low.whiskulook", "bad", "number", js(head({"fill": "#000000", "points": [[1, -50.01], [2, 2], [3, 1]]})))
add("bad-number-huge.whiskulook", "bad", "number",
    '{"whiskuLook":1,"name":"T","base":"black","parts":{"head":[{"fill":"#000000","points":[[1e400,1],[2,2],[3,1]]}]}}')
add("bad-holes-object.whiskulook", "bad", "type", js(head({"fill": "#000000", "points": TRI, "holes": {}})))
add("bad-hole-number.whiskulook", "bad", "type", js(head({"fill": "#000000", "points": TRI, "holes": [5]})))
add("bad-hole-two-points.whiskulook", "bad", "holes", js(head({"fill": "#000000", "points": TRI, "holes": [[[1, 1], [2, 2]]]})))
add("bad-hole-point-range.whiskulook", "bad", "number", js(head({"fill": "#000000", "points": TRI, "holes": [[[1, 1], [2, 2], [3, 999]]]})))
add("bad-width-missing.whiskulook", "bad", "width", js(head({"stroke": "#000000", "points": TRI})))
add("bad-width-zero.whiskulook", "bad", "width", js(head({"stroke": "#000000", "width": 0, "points": TRI})))
add("bad-width-negative.whiskulook", "bad", "width", js(head({"stroke": "#000000", "width": -1, "points": TRI})))
add("bad-width-big.whiskulook", "bad", "width", js(head({"stroke": "#000000", "width": 12.5, "points": TRI})))
add("bad-width-string.whiskulook", "bad", "type", js(head({"stroke": "#000000", "width": "2", "points": TRI})))
add("bad-smooth-string.whiskulook", "bad", "type", js(head({"fill": "#000000", "points": TRI, "smooth": "yes"})))
add("bad-several.whiskulook", "bad", "color,number,width,name", js({
    "whiskuLook": 1, "name": "", "base": "black",
    "parts": {"head": [{"fill": "red", "points": TRI},
                       {"stroke": "#000000", "width": 20, "points": [[1, 1], [500, 1]]}]}}))


# More shapes than suggested load, with a note (many-shapes): there's no limit on shapes, only on points and area.
add("ok-many-shapes-head.whiskulook", "ok", "-", js(head(*[FILL] * 7)))
add("ok-many-shapes-ear.whiskulook", "ok", "-", js(look(parts={"rightEar": [FILL] * 4})))
add("ok-many-shapes-leg.whiskulook", "ok", "-", js(look(parts={"leftHindBack": [FILL] * 4})))
# A fill covering a whole part (the head, a leg, the tail: a 4-cornered rectangle round the 0–100 grid) counts its 4
# points (on the head + 15, like every head shape). On a leg or the tail, a rectangle a little short of the grid is
# counted edge by edge.
check_part("head", [rect(0, 100, 0, 100)], 4 + HEAD_SHAPE_POINTS)
check_part("leftArmFront", [rect(-5, 105, -15, 115)], 4 + SHAPE_POINTS)
add("ok-whole-part.whiskulook", "ok", "-", js(look(parts={
    "head": [rect(0, 100, 0, 100), rect(10, 90, 2, 6)], "leftArmFront": [rect(-5, 105, -15, 115)], "tail": [rect(0, 100, 0, 100)]})))
assert cost(rect(0, 99, 0, 100), "tail") > 4 + SHAPE_POINTS   # (on the head a fill counts its corners anyway)
add("ok-whole-part-not.whiskulook", "ok", "-", js(look(parts={"head": [rect(0, 100, 0, 90)], "tail": [rect(0, 99, 0, 100)]})))
# The same corners in bow-tie order are two triangles, counted edge by edge.
BOW_TIE = {"fill": "#000000", "smooth": False, "points": [[0, 0], [100, 100], [100, 0], [0, 100]]}
assert cost(BOW_TIE, "leftArmFront") > 4 + SHAPE_POINTS
add("ok-whole-part-bowtie.whiskulook", "ok", "-", js(look(parts={"leftArmFront": [BOW_TIE]})))

# A look on the Shorthair or Orange & white gets the cat's own pattern (shared/looks/) under its paint, and the two count
# together toward the limits.
with open(os.path.join(HERE, "..", "..", "shared", "looks", "orangeWhite.whiskulook"), encoding="utf-8") as fh:
    OW_PARTS = json.load(fh)["parts"]
ow_head = sum(cost(x, "head") for x in OW_PARTS["head"])
ow_length = head_length(OW_PARTS["head"])
rest_head = head_points_fills(HEAD_MAX - ow_head, ow_length)
check_part("head", rest_head, HEAD_MAX - ow_head)
add("ok-base-pattern-points.whiskulook", "ok", "-", js(look(base="orangeWhite", parts={"head": rest_head})))
add("warn-base-pattern-points.whiskulook", "warn", "limit-points",
    js(look(base="orangeWhite", parts={"head": head_points_fills(HEAD_MAX + 1 - ow_head, ow_length)})))
# The base cat's pattern counts toward the head's outline too.
rest_len = head_length_fills(HEAD_LENGTH - ow_length)
assert ow_length + head_length(rest_len) == HEAD_LENGTH
add("ok-base-pattern-length.whiskulook", "ok", "-", js(look(base="orangeWhite", parts={"head": rest_len})))
add("warn-base-pattern-length.whiskulook", "warn", "limit-length",
    js(look(base="orangeWhite", parts={"head": head_length_fills(HEAD_LENGTH + 1 - ow_length)})))
ow_ear_area2 = part_area2(OW_PARTS["leftEar"])
assert ow_ear_area2 + part_area2([rect(0, 40, 0, 40)]) <= AREA2_LIMIT < ow_ear_area2 + part_area2([rect(0, 40, 0, 50)])
add("ok-base-pattern-area.whiskulook", "ok", "-", js(look(base="orangeWhite", parts={"leftEar": [rect(0, 40, 0, 40)]})))
add("warn-base-pattern-area.whiskulook", "warn", "limit-area",
    js(look(base="orangeWhite", parts={"leftEar": [rect(0, 40, 0, 50)]})))

b_max = [poly(118, r=5) for _ in range(4)]   # straight edges are not cut on the belly: 4 × (118 + 7)
check_part("belly", b_max, SURFACE_MAX)
add(f"ok-points-belly-{SURFACE_MAX}.whiskulook", "ok", "-", js(look(parts={"belly": b_max})))
b_over = [poly(118, r=5) for _ in range(3)] + [poly(119, r=5)]
check_part("belly", b_over, SURFACE_MAX + 1)
add("warn-limit-points-belly.whiskulook", "warn", "limit-points", js(look(parts={"belly": b_over})))
add(f"ok-points-head-{HEAD_MAX}.whiskulook", "ok", "-", js(look(parts={"head": head_points_fills(HEAD_MAX)})))
add("warn-limit-points-head.whiskulook", "warn", "limit-points", js(look(parts={"head": head_points_fills(HEAD_MAX + 1)})))
# The head's outline: at most HEAD_LENGTH pieces; a comb (a long outline on few corners) goes far past it but loads.
add(f"ok-length-head-{HEAD_LENGTH}.whiskulook", "ok", "-", js(look(parts={"head": head_length_fills(HEAD_LENGTH)})))
add("warn-limit-length-head.whiskulook", "warn", "limit-length", js(look(parts={"head": head_length_fills(HEAD_LENGTH + 1)})))
comb_head = head_fills(HEAD_MAX)
assert sum(cost(x, "head") for x in comb_head) == HEAD_MAX and head_length(comb_head) > 10 * HEAD_LENGTH
add("warn-limit-length-comb.whiskulook", "warn", "limit-length", js(look(parts={"head": comb_head})))
head_poly = poly(40, r=40, smooth=False)   # long straight edges: on the head a fill counts only its corners
assert cost(head_poly, "head") == 40 + HEAD_SHAPE_POINTS < drawn(head_poly, "head"), cost(head_poly, "head")
add("ok-points-head-corners.whiskulook", "ok", "-", js(look(parts={"head": [head_poly]})))
add(f"ok-points-belly-smooth-{SURFACE_MAX}.whiskulook", "ok", "-", js(look(parts={"belly": smooth_shapes("belly", SURFACE_MAX)})))
add("warn-limit-points-belly-smooth.whiskulook", "warn", "limit-points", js(look(parts={"belly": smooth_shapes("belly", SURFACE_MAX + 1)})))
add(f"ok-points-ear-{EAR_MAX}.whiskulook", "ok", "-", js(look(parts={"rightEar": [poly(EAR_MAX - SHAPE_POINTS)]})))
add("warn-limit-points-ear.whiskulook", "warn", "limit-points", js(look(parts={"rightEar": [poly(EAR_MAX + 1 - SHAPE_POINTS)]})))
add(f"ok-points-ear-smooth-{EAR_MAX}.whiskulook", "ok", "-", js(look(parts={"leftEar": smooth_shapes("leftEar", EAR_MAX)})))
add("warn-limit-points-ear-smooth.whiskulook", "warn", "limit-points", js(look(parts={"leftEar": smooth_shapes("leftEar", EAR_MAX + 1)})))
add(f"ok-points-tail-{BENDING_MAX}.whiskulook", "ok", "-", js(look(parts={"tail": bending_fills("tail", BENDING_MAX)})))
add("warn-limit-points-tail.whiskulook", "warn", "limit-points", js(look(parts={"tail": bending_fills("tail", BENDING_MAX + 1)})))
leg_poly = poly(40, r=40, smooth=False)   # straight edges still cut on legs
n_leg = cost(leg_poly, "rightArmFront")
assert 40 < n_leg <= BENDING_MAX, n_leg
add("ok-points-leg-straight-split.whiskulook", "ok", "-", js(look(parts={"rightArmFront": [leg_poly]})))
add(f"ok-points-leg-{BENDING_MAX}.whiskulook", "ok", "-", js(look(parts={"rightArmBack": bending_fills("rightArmBack", BENDING_MAX)})))
add("warn-limit-points-leg.whiskulook", "warn", "limit-points", js(look(parts={"rightArmBack": bending_fills("rightArmBack", BENDING_MAX + 1)})))

# strokes count 6 times
sh = [stroke_drawn("belly", 80), poly(6, r=1)]   # 480 + 7 + 6 + 7
check_part("belly", sh, SURFACE_MAX)
add(f"ok-stroke-weight-belly-{SURFACE_MAX}.whiskulook", "ok", "-", js(look(parts={"belly": sh})))
sh = [stroke_drawn("belly", 80), poly(7, r=1)]   # 480 + 7 + 7 + 7
check_part("belly", sh, SURFACE_MAX + 1)
add("warn-limit-points-stroke-belly.whiskulook", "warn", "limit-points", js(look(parts={"belly": sh})))
sh = [stroke_drawn("leftHindFront", 22), TINY_QUAD]   # 132 + 7 + 4 + 7
check_part("leftHindFront", sh, BENDING_MAX)
add(f"ok-stroke-weight-leg-{BENDING_MAX}.whiskulook", "ok", "-", js(look(parts={"leftHindFront": sh})))
sh = [stroke_drawn("leftHindFront", 22), TINY_PENTA]   # 132 + 7 + 5 + 7
check_part("leftHindFront", sh, BENDING_MAX + 1)
add("warn-limit-points-stroke-leg.whiskulook", "warn", "limit-points", js(look(parts={"leftHindFront": sh})))
sh = [stroke_drawn("head", 80), poly(10, r=1)]   # on the head a line counts 12 times: 960 + 15 + 10 + 15
check_part("head", sh, HEAD_MAX)
add(f"ok-stroke-weight-head-{HEAD_MAX}.whiskulook", "ok", "-", js(look(parts={"head": sh})))
sh = [stroke_drawn("head", 80), poly(11, r=1)]   # 960 + 15 + 11 + 15
check_part("head", sh, HEAD_MAX + 1)
add("warn-limit-points-stroke-head.whiskulook", "warn", "limit-points", js(look(parts={"head": sh})))
sh = [stroke_drawn("rightEar", 7), TINY_QUAD]   # 42 + 7 + 4 + 7
check_part("rightEar", sh, EAR_MAX)
add(f"ok-stroke-weight-ear-{EAR_MAX}.whiskulook", "ok", "-", js(look(parts={"rightEar": sh})))
sh = [stroke_drawn("rightEar", 7), TINY_PENTA]   # 42 + 7 + 5 + 7
check_part("rightEar", sh, EAR_MAX + 1)
add("warn-limit-points-stroke-ear.whiskulook", "warn", "limit-points", js(look(parts={"rightEar": sh})))
# A straight stroke on the head counts by its length too, measured on the head ball (past the map it counts almost
# nothing): a zigzag across the face is well over the limit with the stroke weight.
long_line = {"stroke": "#000000", "width": 12, "smooth": False,
             "points": [[0, 20], [100, 20], [0, 35], [100, 35], [0, 50], [100, 50], [0, 65], [100, 65]]}
assert cost(long_line, "head") > HEAD_MAX, cost(long_line, "head")
add("warn-limit-points-stroke-straight-head.whiskulook", "warn", "limit-points", js(head(long_line)))
sh = [{"stroke": "#000000", "width": 2, "points": [[20, 20], [40, 30], [60, 20]]}]   # smooth stroke on the tail
add("ok-stroke-smooth-tail.whiskulook", "ok" if cost(sh[0], "tail") <= BENDING_MAX else "bad", "-", js(look(parts={"tail": sh})))
assert cost(sh[0], "tail") <= BENDING_MAX

add("ok-area-15000.whiskulook", "ok", "-", js(head({"fill": "#000000", "smooth": False,
                                                      "points": [[0, -25], [100, -25], [100, 125], [0, 125]]})))
add("warn-limit-area.whiskulook", "warn", "limit-area", js(head({"fill": "#000000", "smooth": False,
                                                                "points": [[0, -25], [100, -25], [100, 125.01], [0, 125.01]]})))
add("warn-limit-area-holes-count.whiskulook", "warn", "limit-area", js(look(parts={"belly": [{   # belly: few points
    "fill": "#000000", "smooth": False, "points": [[0, 0], [100, 0], [100, 100], [0, 100]],
    "holes": [[[10, 10], [90, 10], [90, 90], [10, 90]]]}]})))   # 10000 + 6400
add("ok-holes-outside.whiskulook", "ok", "-", js(head({
    "fill": "#000000", "points": [[10, 10], [30, 10], [20, 30]],
    "holes": [[[60, 60], [80, 60], [70, 80]], [[40, 40], [45, 40], [42, 45]]]})))   # islands: rings outside the first

# ---------------------------------------------------------------- loads, with warnings
add("warn-unknown-key.whiskulook", "warn", "unknown-key", js(look(colour="#000000")))
add("warn-unknown-color.whiskulook", "warn", "unknown-key", js(look(colors={"noze": "#000000", "nose": "#000000"})))
add("warn-unknown-color-bad-value.whiskulook", "warn", "unknown-key", js(look(colors={"noze": 5})))
add("warn-unknown-part.whiskulook", "warn", "unknown-part", js(look(parts={"haed": [FILL]})))
add("warn-unknown-part-anything.whiskulook", "warn", "unknown-part", js(look(parts={"chin": "not even a list"})))
add("warn-unknown-shape-key.whiskulook", "warn", "unknown-key", js(head({"fill": "#000000", "points": TRI, "colour": 1})))
add("warn-stroke-holes.whiskulook", "warn", "stroke-ignores", js(head({"stroke": "#000000", "width": 1, "points": TRI, "holes": "x"})))
add("warn-fill-width.whiskulook", "warn", "stroke-ignores", js(head({"fill": "#000000", "points": TRI, "width": "x"})))

# ---------------------------------------------------------------- write
for f in os.listdir(HERE):
    if f.endswith(".whiskulook"):
        os.remove(os.path.join(HERE, f))
names = set()
lines = [
    "# Written by make-fixtures.py (don't edit by hand). <file> <ok|bad|warn> <codes or ->",
]
for name, kind, codes, data in cases:
    assert name not in names, name
    names.add(name)
    with open(os.path.join(HERE, name), "wb") as fh:
        fh.write(data)
    lines.append(f"{name} {kind} {codes}")
with open(os.path.join(HERE, "expected.txt"), "w") as fh:
    fh.write("\n".join(lines) + "\n")
print(f"{len(cases)} look test files written")
