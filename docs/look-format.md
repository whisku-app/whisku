# Look files (`.whiskulook`)

A look is paint on top of one of Whisku's four cats: patches, spots, stripes and colors. Looks are made on
whisku.app or by an AI agent, and added to Whisku in Settings › Cat. This is format version 1 (draft until
Whisku 1.6.0).

## The file

- One JSON object, UTF-8 (a BOM is allowed), at most 512 KB.
- Strict JSON: no comments, no trailing commas, no NaN or Infinity, no duplicate keys, nesting at most 16 deep.
- Keys starting with `_` are comments and are ignored. Other unknown keys are ignored too, so newer files still load
  in older versions of Whisku; `--look-check` warns about each one.

```json
{
  "whiskuLook": 1,
  "name": "Mochi",
  "base": "black",
  "colors": { "nose": "#E8A0A8" },
  "parts": {
    "belly": [ { "fill": "#F4F1EA", "points": [[42,38],[55,32],[64,44],[66,67],[60,88],[48,94],[38,81],[37,57]] } ],
    "rightArmFront": [ { "fill": "#F4F1EA", "smooth": false, "points": [[74,-20],[120,-20],[120,120],[74,120]] } ],
    "tail": [ { "stroke": "#2A2522", "width": 1.5, "points": [[30,20],[30,80]] } ]
  }
}
```

| Key | Rule |
|---|---|
| `whiskuLook` | Required: `1`. A higher number means the look needs a newer Whisku. |
| `name` | Required: 1–40 characters after control and bidi-override characters are removed and the ends trimmed. |
| `base` | Required: `black`, `siamese`, `shorthair`, `orangeWhite` or `blank`. Anything the look doesn't paint stays as on this cat. The Shorthair and the orange-and-white cat are themselves looks on the black cat (`shared/looks/`): on either base, their colors and paint come first and the look's own go on top. `blank` is the black cat's shape with its own colors: `fur` `#FFFFFF`, `whiskers` `#8A8F96`, `outline` `#B4B9BF` and `bodyOutline` `#9AA0A6`, each replaced by the look's own; elsewhere (Cat Link, after Delete) it counts as `black`. |
| `colors` | Optional: `fur`, `nose`, `mouth`, `whiskers`, `outline`, `bodyOutline`, `pads`, `eyes` (see below). |
| `parts` | Optional: part name → list of shapes. |
| `shape` | Reserved for later (body shape); ignored. |

Colors are `"#RRGGBB"` or `"#RRGGBBAA"` (sRGB). Paint is solid: a shape's `fill` or `stroke` in `"#RRGGBBAA"` loads
with a warning (`see-through`) and is drawn without its see-through part. Only these cat colors may be see-through.

- `fur`: the cat's main color: the body, legs, ears and tail, under all the paint (the Shorthair's gray, the
  orange-and-white cat's white). The Siamese keeps its dark points, and the Shorthair and orange-and-white cats their
  patterns, which are paint.
- `nose`, `mouth`: the cats have neither by default; setting a color adds a small nose, or an "ω" mouth under it.
- `whiskers`, `pads` (the pad on the back of a paw).
- `eyes`: the iris, the closed eyes' lines, and the glow on the keys and the sparkles. Without it, the base cat's own
  eye color. The six eye colors of the built-in cats (`#C9F240`, `#5EC7FA`, `#FAC238`, `#73EBF5`, `#D9AD55`, `#DAB257`)
  keep their own glow, and `#DAB257` its two-tone ring. Over Cat Link a friend sees the closest of these six.
- `outline`: the lines on the legs and paws (and the Siamese's line round its body, unless `bodyOutline` is set). The
  editor calls it "Leg lines".
- `bodyOutline`: the cats have none by default; setting a color adds a 1.5-unit line round the head and body, the
  ears, the tail and the tucked hind paws (the legs keep their `outline` lines), so a light cat shows on a light
  window. The editor calls it "Outline". The `blank` base has one of its own.

## Parts

`head`, `leftEar`, `rightEar`, `belly`, `back`, `leftArmFront`, `leftArmBack`, `rightArmFront`, `rightArmBack`,
`leftHindFront`, `leftHindBack`, `rightHindFront`, `rightHindBack`, `tail`.

- Left and right are as you look at the cat. Front is the fur side, Back the pad side.
- Each part has its own grid, 0–100 on both axes, that moves with it. The grids of the legs and the tail bend with
  them. Ears and legs are mirrored left and right, so the same numbers paint a matching pair.
- No pose shows `back`, `leftHindFront`, `leftHindBack` or `rightHindBack` yet; paint on them is kept for later poses.
  `rightHindFront` shows when the cat presses a key with its hind foot.

### Where each grid sits

| Part | u (0 → 100) | v (0 → 100) |
|---|---|---|
| `head` | across the face, left to right (as you look), the middle of the face at 50; the eyes at about `u` 35 and 65 | down the face, from over the top of the head to under the chin, the middle at 50; the eyes at about `v` 49, the nose 61, under the chin 92 |
| `belly` | across the body, left to right | from the chest (0) to the bottom (100); `v` below 0 goes on up behind the head (−50: level with its middle), showing wherever the head doesn't cover it |
| `leftEar`, `rightEar` | from the inner edge of the ear's base to its outer edge | from the base up past the tip |
| arms and hind legs | along the leg, from the shoulder or hip to the tip of the paw | across, from the inner edge (toward the cat's middle) to the outer edge |
| `tail` | along the tail, from its base to the very tip | across, from its upper edge to its lower edge (as it rests) |

- The head is a ball laid out flat: an egg shape round the head center, 47.5 cat units to each side, 40 up, 30 down to
  under the chin and 29.6 deep (the eyes sit on it). Its grid is the **face map**, like a photo of the face from the
  front that goes on round the sides, the top and under the chin: a disk centred on the face, (50, 50). Paint within
  about 42 of the middle is on the head's front as seen face on; beyond that it wraps round the sides, the top and under
  the chin and comes into view only when the head turns or tilts that way. The disk ends about 51 from the middle
  (before the back of the head): a point farther out is taken at that distance in its direction. When the cat turns its
  head, the paint turns with it, and paint that turns round the back of the ball is hidden. The head covers the belly
  paint wherever it is. The Siamese mask keeps to the same edge.
- The face map, exactly: the egg is taken as a unit ball (`x / 47.5`, `y / 40` above the middle or `/ 30` below,
  `z / 29.6`, y down, z toward you) and laid flat by an equal-area map centred on the face (Lambert azimuthal): a grid
  point (u, v) is `X = (u / 50 − 1) × 1.7`, `Y = (v / 50 − 1) × 1.7`; if `r = √(X² + Y²)` is over 1.72, X and Y are
  scaled to make it 1.72; then with `s = √(1 − r² / 4)` the ball point is `(47.5 X s, b Y s, 29.6 (1 − r² / 2))`, `b`
  = 40 when `Y` is below 0, else 30.
- The belly paint moves with the body, and its chest turns a little with the head: when the cat looks aside, the
  outline beside the neck moves with the head, and the paint moves sideways with it by the same amount. That's 8.7 cat
  units with the head turned all the way, for paint from `v` about −43 up, fading along the outline's curve to none at
  `v` about 63 (the hips).
- The front legs are drawn over the belly paint. A leg grows out of the chest: it fades in from see-through near the
  shoulder, so belly paint behind the top of a leg shows through softly and is covered lower down. A leg with paint
  fades in as one layer, fur and paint together. A moving arm (typing, the mouse, waving, covering the eyes) fades in
  over a shorter stretch than a sitting leg, so it's solid where it leaves the body.
- Even so, the outline beside the neck can stand up to about 14 cat units off where it is at rest (the head also tilts,
  and the cat leans while typing). Belly paint
  that reaches the body's side near the neck should go on past the outline: about 16 `u` at `v` −50, 13 at −20, 9 at
  0, 4 at 22 and none from about `v` 58; otherwise the base fur shows there when the head turns. The
  editor on whisku.app does this by itself.
- The ear grid is a slanted square that moves with the ear (base along the bottom, the tip at the top middle); paint
  outside the ear is cut off.
- Leg and tail grids bend with them, measured by length along the middle, so a white sock from `u` 74 to 100 covers
  the paw at any pose. The paw is about a quarter wider than the leg, so let a sock reach past the leg's edges too
  (for example `v` −15 to 115). Paint past the ends or edges goes on straight and is cut off at the outline.
- The tucked hind paws (while sitting) belong to the belly: its paint shows on them, down to the curved line under each
  paw, at about `u` 16–33 (left) and 67–84 (right), `v` 83–103.

## Shapes

- `fill` (a filled shape) or `stroke` (a line) with a color: exactly one of them.
- `points`: `[u, v]` pairs from −50 to 150. Paint outside the part is cut off at its outline. A fill needs at least
  3 points, a stroke at least 2.
- `holes` (fills only): rings of at least 3 points each, cut out of the fill.
- `smooth` (default `true`): a smooth curve through the points; `false` keeps straight edges.
- `width` (strokes only, required): more than 0, at most 12, in cat units (the cat is drawn on a 360 × 320 canvas).

## Limits

- A file may be at most 512 KB; a bigger one is refused unread.
- Shapes, points and outlines have no limits: Whisku draws a look's paint from pictures it makes once when the look
  loads, so a frame costs the same however much paint there is. Paint is solid, so shapes may cover each other freely.
- **A whole part:** on the head, a leg or the tail, a fill that's a four-cornered rectangle (no holes, its corners in
  order round it) covering the part's whole 0–100 grid is drawn as one fill of the part's own outline (on the head:
  wherever head paint can show).
- Put the paint of one color in one shape if you like: the first ring in `points`, the others in `holes` (rings that
  cross each other draw wrongly; separate islands are fine).

### How edges are cut

Where Whisku draws a look point by point (without the GPU), every app cuts edges the same way, with whole numbers. A
smooth curve, every line, and every edge on the head, a leg or the tail are cut into pieces of at most 5 cat units
(those bend or wrap around the head); straight edges of filled shapes on the belly, back and ears are drawn whole.

1. Round each coordinate to hundredths of a grid unit, half away from zero: `c = round(x × 100)`.
2. Each part has a size at rest, in cat units for its whole grid (u, v): head 160 × 160, belly and back 104 × 76,
   ears 28 × 45, legs 60 × 16 (u runs along the leg), tail 70 × 11 (u runs along the tail).
3. A segment from point p to point q with `du = c(q.u) − c(p.u)` and `dv = c(q.v) − c(p.v)` is drawn with `k`
   pieces: the smallest `k ≥ 1` with `(50000 × k)² ≥ (du × size.u)² + (dv × size.v)²`.
   On the head, instead: take `m`, the same count with 10000 in place of 50000 (1-unit steps); the points
   `(c(p.u) + du × j / m) / 100`, `(c(p.v) + dv × j / m) / 100` for `j` = 0 … m; each moved onto the head ball through
   the face map (above); `L` = the sum of the straight distances between neighbors; `k = max(1, ⌈L / 5 − 10⁻⁹⌉)`.
4. A ring (a fill's `points`, or a hole) is drawn with the sum of `k` over its segments, the last point joined to the
   first. A stroke: the sum over its segments, plus 1. Where edges aren't cut (straight edges of fills, `"smooth":
   false`, on the belly, back and ears), a ring is drawn with its own points. A whole-part fill (above) is drawn with
   its 4. A shape's drawn points are those of all its rings.

## Adding a look to Whisku

- Every cat in Settings › Cat › Look is a look file, the four built-in cats too. Whisku saves them in the looks folder
  at its first start (each only its base cat and `eyes`, named in Whisku's language), and again whenever the folder has
  no looks. Updating from Whisku 1.5 keeps the cat and eye color worn so far.
- Settings › Cat › **Import…** checks the file, copies it into the looks folder and puts it on the cat. A file with
  errors isn't added; Whisku lists what's wrong.
- Or save the file straight into the looks folder: it shows up in Settings › Cat › Look the next time Settings opens.
  - Mac: `~/Library/Application Support/Whisku/Looks/`
  - Windows: `%APPDATA%\Whisku\Looks\`
- **Delete** moves the worn look's file to the Trash (Recycle Bin on Windows); the cat then wears another look (one on
  the same base cat if there is one).
- The color row (**Eye color**, **Outline**, **Nose**, **Mouth**) sets `eyes`, `bodyOutline`, `nose` and `mouth`; ×
  takes a key out. Each opens the system color picker with colors to start from (six; five for the eyes): on the Mac
  under the picker, on Windows as the Color dialog's custom colors. A change shows on the cat at once, and **Reset**
  and **Save** appear: Reset throws the changes away (the file never changed), Save writes them into the worn look's
  file. Leaving the look with changes not saved (another look, Import…, closing Settings) asks Save / Don't Save /
  Cancel. Whisku writes the file back with each top-level key on its own line, and each color and part too; every
  other key, comments included, stays as it was, and a changed color keeps its place.
- **Return to default**, left of the Look list, shows for a built-in cat whose file isn't as it came (its base cat and
  own eye color, nothing else). After asking, it writes that back into the file, keeping the look's name. Whisku
  remembers which four files are its built-in cats.
- A friend over Cat Link sees your look's base cat.

## Checking a file

- `Whisku --look-check <file>` prints `OK` (with each painted part's number of shapes) or one line per problem, then exits
  with 0 (the look loads), 1 (refused) or 2 (the file can't be read).
- `Whisku --look-preview <file> <out.png>` also draws the look in eight poses (sitting, typing, the mouse, waving,
  covering its eyes, grumpy, the hind foot, asleep).
- On a Mac the program is `/Applications/Whisku.app/Contents/MacOS/Whisku`. On Windows it's `Whisku.exe`; it's a
  windowed program, so a shell only waits for it and shows its output when the output is piped, for example
  `.\Whisku.exe --look-check mochi.whiskulook | Out-String` in PowerShell.
- `tests/looks/` holds the test files both apps must agree on (`--look-selftest tests/looks`, run in CI).
