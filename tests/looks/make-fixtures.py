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
REST = {"head": (104, 86), "belly": (104, 76), "back": (104, 76), "leftEar": (28, 45), "rightEar": (28, 45),
        "tail": (70, 11)}          # every other part (legs): (60, 16)
SURFACE, EAR = {"head", "belly", "back"}, {"leftEar", "rightEar"}


def rest(part):
    return REST.get(part, (60, 16))


def centi(x):
    y = x * 100
    return int(math.floor(abs(y) + 0.5)) * (1 if y >= 0 else -1)   # half away from zero


def pieces(du, dv, size):
    d = (du * size[0]) ** 2 + (dv * size[1]) ** 2
    k = 1
    while (30000 * k) ** 2 < d:
        k += 1
    return k


def ring_points(ring, closed, split, size):
    n = len(ring)
    if not split or n < 2:
        return n
    total = sum(pieces(centi(ring[(i + 1) % n][0]) - centi(ring[i][0]),
                       centi(ring[(i + 1) % n][1]) - centi(ring[i][1]), size)
                for i in range(n if closed else n - 1))
    return total + (0 if closed else 1)


def drawn(shape, part):
    split = shape.get("smooth", True) or (part not in SURFACE and part not in EAR)
    fill = "fill" in shape
    return (ring_points(shape["points"], fill, split, rest(part))
            + sum(ring_points(h, True, split, rest(part)) for h in shape.get("holes", [])))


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
parts_all = ["head", "leftEar", "rightEar", "belly", "back", "leftArmFront", "leftArmBack", "rightArmFront",
             "rightArmBack", "leftHindFront", "leftHindBack", "rightHindFront", "rightHindBack", "tail"]
add("ok-everything.whiskulook", "ok", "-", js({
    "_comment": "keys starting with _ are comments",
    "whiskuLook": 1,
    "name": "Evéry 猫 \U0001F431",
    "base": "orangeWhite",
    "colors": {"fur": "#aabbcc", "nose": "#AABBCC80", "mouth": "#000000", "whiskers": "#FFFFFF",
               "outline": "#123456", "pads": "#FFC0CB", "eyes": "#33AA33", "_note": "ignored"},
    "parts": {p: [{"fill": "#80808080", "points": TRI, "smooth": False, "_why": "test"},
                  {"stroke": "#000000", "width": 12, "points": [[-50, -50], [150, 150]], "smooth": True}]
              for p in parts_all},
    "shape": {"earSize": 1.2, "anything": ["is", "ignored"]},
}, pretty=True))
add("ok-bom.whiskulook", "ok", "-", b"\xef\xbb\xbf" + js(look()).encode())
add("ok-name-cleaned.whiskulook", "ok", "-", js(look(name="  ‮Mochi\u0007　 ")))
add("ok-name-40.whiskulook", "ok", "-", js(look(name="猫" * 39 + "\U0001F431")))
add("ok-escapes.whiskulook", "ok", "-",
    '{"whiskuLook":1,"name":"\\u732b \\ud83d\\udc31 \\"Q\\" \\\\ \\/","base":"shorthair","parts":{}}')
add("ok-numbers.whiskulook", "ok", "-",
    '{"whiskuLook":1.0e0,"name":"N","base":"black","parts":{"head":[{"fill":"#000000",'
    '"points":[[-50,150],[-0.0,1E2],[0.5e-3,-5E+1]]}]}}')


def straight_stroke(part, target, v=50.0):
    """A straight stroke along u (back and forth) drawn with exactly `target` points on a leg or the tail."""
    if part in SURFACE or part in EAR:
        raise ValueError("on surfaces and ears a straight stroke is drawn with its own points")
    pts = [[-50, v]]
    while True:
        sh = {"stroke": "#000000", "width": 1, "smooth": False, "points": pts}
        left = target - drawn(sh, part)            # points still to add
        x0 = pts[-1][0]
        direction = 1 if x0 < 50 else -1
        full = pts + [[x0 + direction * 200, v]]
        if drawn({**sh, "points": full}, part) < target:
            pts = full
            continue
        for c in range(1, 20001):
            trial = pts + [[x0 + direction * c / 100, v]]
            if drawn({**sh, "points": trial}, part) == target:
                return {**sh, "points": trial}
        raise ValueError((part, target, left))


def zigzag(n, v0=10.0):
    """A straight stroke of n points (drawn with n points on surfaces and ears)."""
    return {"stroke": "#000000", "width": 1, "smooth": False,
            "points": [[(i * 7) % 100, v0 + (i % 2) * 5] for i in range(n)]}


def poly(n, cx=50.0, cy=50.0, r=10.0, smooth=False):
    pts = [[round(cx + r * math.cos(2 * math.pi * i / n), 2), round(cy + r * math.sin(2 * math.pi * i / n), 2)]
           for i in range(n)]
    return {"fill": "#000000", "smooth": smooth, "points": pts}


def smooth_shapes(part, target):
    """A smooth 12-point blob plus smooth lines, drawn together with exactly `target` points on `part`."""
    shapes = [poly(12, 50, 50, 20 if part in SURFACE else 6, smooth=True)]
    left = target - drawn(shapes[0], part)
    v = -50.0
    while left > (30 if part in EAR else 80):   # whole lines first, then one diagonal line of the exact length
        line = {"stroke": "#000000", "width": 1, "points": [[-50, v], [150, v]]}
        shapes.append(line)
        left -= drawn(line, part)
        v += 10
    for c in range(1, 20001):
        line = {"stroke": "#000000", "width": 1, "points": [[-50, -50], [-50 + c / 100, -50 + c / 100]]}
        if drawn(line, part) == left:
            return shapes + [line]
    raise ValueError((part, target))


def check_part(part, shapes, points, area2_max=None):
    got = sum(drawn(x, part) for x in shapes)
    assert got == points, (part, got, points)
    if area2_max is not None:
        assert part_area2(shapes) <= area2_max


AREA2_LIMIT = 15000 * 2 * 10000


def at_limits():
    head = [{"fill": "#000000", "smooth": False, "points": [[0, -25], [100, -25], [100, 125], [0, 125]]}]  # area 15000
    head += [zigzag(42) for _ in range(6)] + [zigzag(44)]                                            # 8 shapes, 300
    check_part("head", head, 300)
    assert part_area2(head) == AREA2_LIMIT
    ear = [poly(20, r=8), poly(20, r=5)]                                                               # 2 shapes, 40
    check_part("leftEar", ear, 40)
    tail = [straight_stroke("tail", 25, v) for v in (10, 30, 50, 70)]                                  # 4 shapes, 100
    check_part("tail", tail, 100)
    belly = smooth_shapes("belly", 300)
    check_part("belly", belly, 300)
    assert len(belly) <= 8
    return look(parts={"head": head, "leftEar": ear, "rightEar": ear, "tail": tail, "leftArmFront": tail,
                       "belly": belly})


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


add("bad-limit-shapes-head.whiskulook", "bad", "limit-shapes", js(head(*[FILL] * 9)))
add("bad-limit-shapes-ear.whiskulook", "bad", "limit-shapes", js(look(parts={"rightEar": [FILL] * 3})))
add("bad-limit-shapes-leg.whiskulook", "bad", "limit-shapes", js(look(parts={"leftHindBack": [FILL] * 5})))

h301 = [zigzag(42) for _ in range(6)] + [zigzag(49)]
check_part("head", h301, 301)
add("bad-limit-points-head.whiskulook", "bad", "limit-points", js(look(parts={"head": h301})))
add("ok-points-belly-smooth-300.whiskulook", "ok", "-", js(look(parts={"belly": smooth_shapes("belly", 300)})))
add("bad-limit-points-belly-smooth.whiskulook", "bad", "limit-points", js(look(parts={"belly": smooth_shapes("belly", 301)})))
add("ok-points-ear-40.whiskulook", "ok", "-", js(look(parts={"rightEar": [poly(40)]})))
add("bad-limit-points-ear.whiskulook", "bad", "limit-points", js(look(parts={"rightEar": [poly(41)]})))
add("ok-points-ear-smooth-40.whiskulook", "ok", "-", js(look(parts={"leftEar": smooth_shapes("leftEar", 40)})))
add("bad-limit-points-ear-smooth.whiskulook", "bad", "limit-points", js(look(parts={"leftEar": smooth_shapes("leftEar", 41)})))
add("ok-points-tail-100.whiskulook", "ok", "-", js(look(parts={"tail": [straight_stroke("tail", 100)]})))
add("bad-limit-points-tail.whiskulook", "bad", "limit-points", js(look(parts={"tail": [straight_stroke("tail", 101)]})))
leg99 = poly(40, r=40, smooth=False)   # straight edges still split on legs
n_leg = drawn(leg99, "rightArmFront")
assert n_leg > 40, n_leg
add("ok-points-leg-straight-split.whiskulook", "ok" if n_leg <= 100 else "bad", "-" if n_leg <= 100 else "limit-points",
    js(look(parts={"rightArmFront": [leg99]})))
add("ok-points-leg-100.whiskulook", "ok", "-", js(look(parts={"rightArmBack": [straight_stroke("rightArmBack", 100)]})))
add("bad-limit-points-leg.whiskulook", "bad", "limit-points", js(look(parts={"rightArmBack": [straight_stroke("rightArmBack", 101)]})))
add("ok-area-15000.whiskulook", "ok", "-", js(head({"fill": "#000000", "smooth": False,
                                                      "points": [[0, -25], [100, -25], [100, 125], [0, 125]]})))
add("bad-limit-area.whiskulook", "bad", "limit-area", js(head({"fill": "#000000", "smooth": False,
                                                                "points": [[0, -25], [100, -25], [100, 125.01], [0, 125.01]]})))
add("bad-limit-area-holes-count.whiskulook", "bad", "limit-area", js(head({
    "fill": "#000000", "smooth": False, "points": [[0, 0], [100, 0], [100, 100], [0, 100]],
    "holes": [[[10, 10], [90, 10], [90, 90], [10, 90]]]})))   # 10000 + 6400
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
