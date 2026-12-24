#!/usr/bin/env python3
"""Writes the heavy looks the speed benchmark wears (bench.yml: `Whisku.exe --bench-render --look <file>`), after the
architecture agent's make-worst-looks.py. Looks have no points or outline budgets since 2026-12-23; these files are
still sized by those old budgets (the numbers below, kept only for that), so the benchmark keeps comparing like with
like. Run it after changing a rule:  python3 tests/looks-bench/make-bench-looks.py
- max-fill-black:  every part filled with wavy fills, as many corners and as long an outline as the old budgets allowed,
  all inside the grid (legs and tail need no clip)
- max-clip-black:  the same, reaching past the grid, so legs and tail are clipped
- max-stroke-black: every part's old point budget spent on width-12 strokes
- stack-all-black: solid whole fills stacked on every part
- comb-all-black: a comb on every part, its outline as long as the old budget allowed
- tabby-bar: an empty look on the Shorthair, so "now - before" is what the silver tabby itself costs
- many-*: as many tiny shapes as the old points allowed; *-alpha: see-through colors (they load with a see-through
  warning and are drawn solid)
- head-comb-black: one head fill shaped like a comb (120 thin teeth), its outline as long as HEAD_PIECES allowed
- head-rim-black: head lines at and past the face map's rim (not for speed: the GPU checks draw it, so the pictures'
  rim rule is checked on Mac and Windows)
"""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SHAPES = {"surface": 6, "ear": 3, "bending": 3}        # the old "many shapes" note (until 2026-12-23)
POINTS = {"surface": 500, "ear": 150, "bending": 150}   # the old point budgets (until 2026-12-23)
LENGTHS = {"surface": 500, "ear": 200, "bending": 200}  # the old outline budgets (5-unit pieces)
CHARGE = 7   # each shape counted this many more
HEAD_POINTS, HEAD_CHARGE, HEAD_WEIGHT = 1000, 15, 12   # the old head budget, shape charge and line weight
HEAD_PIECES = 750    # the old head outline budget, in 5-unit pieces
SIZE = {"head": (160, 160), "belly": (104, 76), "back": (104, 76), "leftEar": (28, 45), "rightEar": (28, 45),
        "tail": (70, 11)}
LEGS = ["leftArmFront", "leftArmBack", "rightArmFront", "rightArmBack", "leftHindFront", "leftHindBack",
        "rightHindFront", "rightHindBack"]
ALL = ["head", "leftEar", "rightEar", "belly", "back"] + LEGS + ["tail"]
COLORS = ["#F4F1EA", "#D98C4A", "#6B4A3A", "#E8C9A0", "#B0B0B0", "#FFFFFF"]


def kind(part):
    return "surface" if part in ("head", "belly", "back") else "ear" if part.endswith("Ear") else "bending"


def limit(part):
    return HEAD_POINTS if part == "head" else POINTS[kind(part)]


def charge(part):
    return HEAD_CHARGE if part == "head" else CHARGE


def weight(part):
    """How many times a stroke's drawn points count."""
    return HEAD_WEIGHT if part == "head" else 6


def max_length(part):
    return HEAD_PIECES if part == "head" else LENGTHS[kind(part)]


def outline(ring, closed, part):
    """What a ring adds to its part's outline: every edge in 5-unit pieces."""
    return drawn(ring, closed, True, part)


def cuts(part):
    """Every edge is drawn in short pieces: legs and the tail bend, head paint wraps around the head."""
    return kind(part) == "bending" or part == "head"


def size(part):
    return SIZE.get(part, (60, 16))


def centi(x):
    y = abs(x * 100)
    r = math.floor(y)
    if y - r >= 0.5:
        r += 1
    return int(r) * (1 if x >= 0 else -1)


def pieces(du, dv, s, step=50000):
    k = 1
    while (step * k) ** 2 < (du * s[0]) ** 2 + (dv * s[1]) ** 2:
        k += 1
    return k


def head_ball_point(u, v):
    # The head ball and its face map (docs/look-format.md): an egg 47.5 to each side, 40 up, 30 down, 29.6 deep, taken as
    # a unit ball and laid flat by an equal-area map centred on the face; the 0-100 square spans 1.7 each way, a point
    # farther than 1.72 from the middle is taken at 1.72. Square roots and arithmetic only, in the checkers' order.
    X, Y = (u / 50 - 1) * 1.7, (v / 50 - 1) * 1.7
    r = math.sqrt(X * X + Y * Y)
    if r > 1.72:
        X, Y = X * 1.72 / r, Y * 1.72 / r
    r2 = X * X + Y * Y
    s = math.sqrt(1 - r2 / 4)
    uy = Y * s
    return (47.5 * X * s, (40 if uy < 0 else 30) * uy, 29.6 * (1 - r2 / 2))


def head_pieces(p, q):
    # A head edge, counted as the checker does: its length on the head ball, in pieces of at most 5 cat units.
    pu, pv, qu, qv = centi(p[0]), centi(p[1]), centi(q[0]), centi(q[1])
    m = pieces(qu - pu, qv - pv, SIZE["head"], 10000)
    length, a = 0.0, head_ball_point(pu / 100, pv / 100)
    for j in range(1, m + 1):
        b = head_ball_point((pu + (qu - pu) * j / m) / 100, (pv + (qv - pv) * j / m) / 100)
        length += math.sqrt((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2 + (b[2] - a[2]) ** 2)
        a = b
    return max(1, math.ceil(length / 5 - 1e-9))


def drawn(points, closed, split, part):
    n = len(points)
    if not split:
        return n
    total = sum(head_pieces(points[i], points[(i + 1) % n]) if part == "head" else
                pieces(centi(points[(i + 1) % n][0]) - centi(points[i][0]),
                       centi(points[(i + 1) % n][1]) - centi(points[i][1]), size(part))
                for i in range(n if closed else n - 1))
    return total + (0 if closed else 1)


def ngon(cx, cy, rx, ry, n):
    return [[round(cx + rx * math.cos(2 * math.pi * i / n), 2), round(cy + ry * math.sin(2 * math.pi * i / n), 2)]
            for i in range(n)]


def fit(part, cx, cy, rx, ry, budget):
    """The polygon with the most points whose drawn count stays within budget."""
    best = None
    for n in range(3, budget + 1):
        ring = ngon(cx, cy, rx, ry, n)
        if drawn(ring, True, cuts(part), part) <= budget:
            best = ring
    return best


def wavy(cx, cy, r, n):
    """A ring of n corners going in and out (0.7 of r every other corner): long edges for few corners, a long outline.
    Scaled to the area a circle of radius r has."""
    def ring(scale):
        return [[round(cx + scale * (1 if i % 2 == 0 else 0.7) * math.cos(2 * math.pi * i / n), 2),
                 round(cy + scale * (1 if i % 2 == 0 else 0.7) * math.sin(2 * math.pi * i / n), 2)] for i in range(n)]
    pts = ring(r)
    area = abs(sum(pts[i][0] * pts[(i + 1) % n][1] - pts[(i + 1) % n][0] * pts[i][1] for i in range(n))) / 2
    return ring(r * math.sqrt(math.pi * r * r / area))


def fills(part, past_grid):
    k = kind(part)
    count, budget = SHAPES[k], limit(part)
    if k == "surface":
        r = math.sqrt(14900 / count / math.pi)                    # big patches, side by side
        centers = [(25, 25), (50, 25), (75, 25), (25, 75), (50, 75), (75, 75)][:count]
        rx = ry = r
    elif k == "ear":
        centers = [(35, 40), (65, 40), (50, 70)][:count]
        rx = ry = 32
    else:
        umax = 90 if part == "tail" else 70
        if past_grid:
            centers = [(15, 50), (50, 50), (88, 50)][:count]
            rx, ry = 26, 40
        else:
            centers = [(umax * (i + 0.5) / count, 50) for i in range(count)]
            rx, ry = umax / count / 2 - 0.5, 49
    def ring_for(cx, cy, n):   # a wavy ring, stretched to rx × ry
        return [[u, round(cy + (v - cy) * ry / rx, 2)] for u, v in wavy(cx, cy, rx, n)]
    out, left, length_left = [], budget, max_length(part)
    for i, (cx, cy) in enumerate(centers):
        # As many corners as the points allow, fewer until its share of the outline budget fits.
        n, share = left // (count - i) - charge(part), length_left // (count - i)
        ring = ring_for(cx, cy, n)
        while n > 3 and outline(ring, True, part) > share:
            n -= 1 if n < 40 else max(1, n // 25)
            ring = ring_for(cx, cy, n)
        left -= len(ring) + charge(part)
        length_left -= outline(ring, True, part)
        out.append({"fill": COLORS[i], "smooth": False, "points": ring})
    return out


def strokes(part):
    """Width-12 straight strokes spending the part's points (each drawn point counts 6 times; within the outline)."""
    k = kind(part)
    count = SHAPES[k]
    out, left = [], limit(part)
    for i in range(count):
        want = (left // (count - i) - charge(part)) // weight(part)
        best = None
        for c in range(1, 9501):   # stay inside the grid (past it the head ball counts nothing more)
            pts = [[5.0, 10 + i * 25 % 90], [round(5 + c / 100, 2), 10 + i * 25 % 90]]
            if drawn(pts, False, True, part) <= want:
                best = pts
            else:
                break
        if best is None:
            break
        left -= weight(part) * drawn(best, False, True, part) + charge(part)
        out.append({"stroke": COLORS[i], "width": 12, "smooth": False, "points": best})
    return out


def paw_bands():
    """Bands over the bottom of the belly (v 75–100), 50 points each, as many as the outline allows: every one reaches
    both tucked hind paws, so each is drawn a second time on the toes (the paws' worst case)."""
    ring = []
    for i in range(50):           # around the band's 250-unit outline in steps of 5
        d = i * 5.0
        ring.append([d, 75.0] if d < 100 else [100.0, d - 25] if d < 125 else [225 - d, 100.0] if d < 225 else [0.0, 325 - d])
    count = min(SHAPES["surface"], LENGTHS["surface"] // outline(ring, True, "belly"))   # as many as the outline allows
    return [{"fill": COLORS[i], "smooth": False, "points": ring} for i in range(count)]


def belly_spikes():
    # Thin spikes from the middle out to the edge of the belly grid (from the architecture agent's worst cases): few
    # counted points and little area, but long edges for the chest turn to cut while the head is turned.
    def box_point(ang):
        dx, dy = math.cos(ang), math.sin(ang)
        t = min(100 / abs(dx) if abs(dx) > 1e-9 else 1e9, 100 / abs(dy) if abs(dy) > 1e-9 else 1e9)
        return [round(50 + dx * t, 2), round(50 + dy * t, 2)]
    colors = ['#F4F1EA', '#D98C4A', '#6B4A3A', '#E8C9A0', '#B0B0B0', '#FFFFFF']
    shapes = []
    for k in range(6):
        pts = []
        for i in range(25):
            a = 2 * math.pi * (i + k / 6) / 25
            pts.append(box_point(a))
            b = a + math.pi / 25
            pts.append([round(50 + 0.6 * math.cos(b), 2), round(50 + 0.6 * math.sin(b), 2)])
        shapes.append({"fill": colors[k], "smooth": False, "points": pts})
    return {"whiskuLook": 1, "name": "Belly spikes", "base": "black", "parts": {"belly": shapes}}


def head_comb(teeth=120):
    """A comb: a bar along the top of the head with `teeth` thin teeth down from it, as tall as HEAD_PIECES allows."""
    def ring(h):
        u0, u1, v0, w = 5.0, 95.0, 8.0, 90.0 / teeth
        pts = [[u0, v0], [u1, v0], [u1, v0 + 3]]
        for k in range(teeth - 1, -1, -1):
            a = u0 + k * w
            pts += [[round(a + w / 2, 2), v0 + 3], [round(a + w / 2, 2), round(v0 + 3 + h, 2)], [round(a, 2), round(v0 + 3 + h, 2)],
                    [round(a, 2), v0 + 3]]
        pts.append([u0, v0 + 3])
        return [p for i, p in enumerate(pts) if i == 0 or p != pts[i - 1]]
    best = ring(0.5)
    for h10 in range(5, 880, 5):
        r = ring(h10 / 10)
        if drawn(r, True, True, "head") > HEAD_PIECES or len(r) + HEAD_CHARGE > HEAD_POINTS:
            break
        best = r
    return [{"fill": COLORS[1], "smooth": False, "points": best}]


def stack_all():
    """Solid whole fills on top of each other on every part, as many as the points allow (the outline too)."""
    parts = {}
    for part in ALL:
        big = [[0, 0], [100, 0], [100, 100], [0, 100]] if cuts(part) else [[-25, -25], [125, -25], [125, 125], [-25, 125]]
        n = limit(part) // (4 + charge(part))
        while n > 1 and n * outline(big, True, part) > max_length(part) and not cuts(part):
            n -= 1
        parts[part] = [{"fill": COLORS[i % 6], "smooth": False, "points": big} for i in range(n)]
    return parts


def comb_all():
    """A comb on every part: a bar with thin teeth, as many as its outline budget allows (few corners)."""
    def comb(teeth):
        w = 92 / (2 * teeth)
        pts = []
        for i in range(teeth):
            a = 4 + 2 * i * w
            pts += [[round(a, 2), 96], [round(a, 2), 4], [round(a + w, 2), 4], [round(a + w, 2), 92]]
        return pts + [[96, 92], [96, 96]]
    parts = {}
    for part in ALL:
        teeth = 1
        while outline(comb(teeth + 1), True, part) <= max_length(part) and len(comb(teeth + 1)) + charge(part) <= limit(part):
            teeth += 1
        parts[part] = [{"fill": COLORS[1], "smooth": False, "points": comb(teeth)}]
    return parts


def write(name, look):
    with open(os.path.join(HERE, name), "w") as fh:
        json.dump(look, fh, separators=(",", ":"))
        fh.write("\n")


def make(name, parts):
    return {"whiskuLook": 1, "name": name, "base": "black", "colors": {"nose": "#E8A0A8", "mouth": "#3A2F2A"}, "parts": parts}


write("max-fill-black.whiskulook", make("Max fills", {p: fills(p, False) for p in ALL}))
write("max-clip-black.whiskulook", make("Max fills past the grid", {p: fills(p, True) for p in ALL}))
write("max-stroke-black.whiskulook", make("Max strokes", {p: strokes(p) for p in ALL}))
write("paw-worst-black.whiskulook", make("Paw worst", {**{p: fills(p, False) for p in ALL}, "belly": paw_bands()}))
write("tabby-bar.whiskulook", {"whiskuLook": 1, "name": "Tabby bar", "base": "shorthair",
                               "_note": "An empty look on the Shorthair: its now minus before (before = the black cat) "
                                        "is what the silver tabby itself costs, the bar every look must stay near."})
write("stack-all-black.whiskulook", make("Stacked fills", stack_all()))
write("comb-all-black.whiskulook", make("Combs", comb_all()))
print("bench looks written")
write("belly-spikes-black.whiskulook", belly_spikes())
# The outline (bodyOutline): the editor's Blank start with no paint, and the heaviest looks with an outline on.
BLANK = {"fur": "#FFFFFF", "whiskers": "#8A8F96", "outline": "#B4B9BF", "bodyOutline": "#9AA0A6"}
write("blank-outline.whiskulook", {"whiskuLook": 1, "name": "Blank", "base": "black", "colors": BLANK})
def outlined(look):
    look["colors"] = {**look["colors"], "bodyOutline": "#9AA0A6"}
    return look


write("max-clip-black-outline.whiskulook", outlined(make("Max fills past the grid, outline", {p: fills(p, True) for p in ALL})))
write("max-stroke-black-outline.whiskulook", outlined(make("Max strokes, outline", {p: strokes(p) for p in ALL})))


# No shape cap since 2026-12-19 (a note past the suggested number), so the worst case by shape count is tiny shapes at
# each part's points limit. A fill triangle of 1 grid unit counts 3 points (one piece per edge even where edges are
# cut), plus 7 for the shape: belly/back 50, ears 6, legs/tail 15; on the head 3 + 15: 55. A 2-point stroke counts
# 2 x 6 + 7 = 19: 26 / 3 / 7; on the head 2 x 12 + 15 = 39: 25. `big`: belly, back
# and ear triangles as large as the outline budget allows. `alpha`: every color at 50% in the file (drawn solid).
PALETTE = ["#F4F1EA", "#D98C4A", "#6B4A3A", "#E8C9A0", "#B0B0B0", "#FFFFFF", "#3A2F2A", "#C46A5A"]


def many_shapes(name, shape, alpha=False, big=False, parts=ALL):
    def color(i):
        return PALETTE[i % len(PALETTE)] + ("80" if alpha else "")

    def spots(part, n):
        umax = 90 if part == "tail" else 70 if part in LEGS else 95
        cols = max(1, int(math.ceil(math.sqrt(n))))
        rows = int(math.ceil(n / cols))
        return [(5 + (umax - 10) * (i % cols) / max(1, cols - 1), 5 + 88 * (i // cols) / max(1, rows - 1)) for i in range(n)]

    out = {}
    for part in parts:
        n = limit(part) // ((3 if shape == "tri" else 2 * weight(part)) + charge(part))
        s = math.sqrt(2 * 14900 / n) if big and shape == "tri" and part in ("belly", "back", "leftEar", "rightEar") else 1.0
        tri = lambda s: [[0, 0], [s, 0], [0, s]]
        while s > 1 and n * outline(tri(s), True, part) > max_length(part):
            s *= 0.95
        shapes = []
        for i, (u, v) in enumerate(spots(part, n)):
            if shape == "tri":
                u0, v0 = (min(u, 100 - s), min(v, 100 - s)) if s > 1 else (u, v)
                shapes.append({"fill": color(i), "smooth": False, "points": [[round(u0, 2), round(v0, 2)],
                               [round(u0 + s, 2), round(v0, 2)], [round(u0, 2), round(v0 + s, 2)]]})
            else:
                shapes.append({"stroke": color(i), "width": 3, "smooth": False,
                               "points": [[round(u, 2), round(v, 2)], [round(u + 1, 2), round(v, 2)]]})
        out[part] = shapes
    return make(name, out)


def see_through(shapes):
    return [{**s, "stroke": s["stroke"] + "80"} if "stroke" in s else {**s, "fill": s["fill"] + "80"} for s in shapes]


write("many-tri-black.whiskulook", many_shapes("Many tiny triangles", "tri"))
write("many-tri-big-black.whiskulook", many_shapes("Many triangles, big", "tri", big=True))
write("many-stroke-alpha-black.whiskulook", many_shapes("Many see-through strokes", "stroke", alpha=True))
write("head25-alpha-black.whiskulook", many_shapes("25 see-through head lines", "stroke", alpha=True, parts=["head"]))
write("max-stroke-alpha-black.whiskulook", make("Max strokes, see-through", {p: see_through(strokes(p)) for p in ALL}))
write("head6-alpha-black.whiskulook", make("6 see-through head lines", {"head": see_through(strokes("head"))}))
write("head-comb-black.whiskulook", make("Head comb", {"head": head_comb()}))


def head_rim():
    """Head lines where the face map stops: a short line in the map's corner (past every turn's reach, pulled onto the
    rim) and a thick ring 55 units from the middle, just past the rim (the review agent's face-map cases)."""
    ring = [[round(50 + 55 * math.cos(math.pi * k / 18), 2), round(50 + 55 * math.sin(math.pi * k / 18), 2)] for k in range(37)]
    return [{"stroke": "#E04020", "width": 4, "smooth": True, "points": [[90, 92], [96, 96], [92, 99]]},
            {"stroke": "#E04020", "width": 12, "smooth": False, "points": ring}]


write("head-rim-black.whiskulook", make("Head lines at the rim", {"head": head_rim()}))
