#!/usr/bin/env python3
"""Finds where Tux's head is in every frame of data/images/creatures/tux/{big,small} and writes
src/object/tux_hat_anchors.inc, the table the Santa hat is placed with (src/object/tux_hat.cpp).

The art has no layers, so the head is found from the picture: the eye is a small white blob and
the beak is a small orange blob next to it (the belly is a big white blob and the feet are orange
blobs far from the eye). The eye is the anchor, and the angle from the eye to the beak, compared
with the standing pose, tilts the hat with the head. Frames where Tux is tumbling or curled up
have no visible eye and are listed by hand below: they are either placed by hand or hidden.

Usage:
  tools/tux_hat_anchors.py                      rewrite src/object/tux_hat_anchors.inc
  tools/tux_hat_anchors.py --preview DIR        also write contact sheets of every frame with the hat on
  tools/tux_hat_anchors.py --check              fail if the committed table is out of date
Needs Pillow.
"""
import argparse
import colorsys
import glob
import math
import os
import re
import sys
from collections import deque

from PIL import Image, ImageDraw

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
TUX = os.path.join(ROOT, "data/images/creatures/tux")
OUT = os.path.join(ROOT, "src/object/tux_hat_anchors.inc")

# Hat art (existing art of the old Santa hat set; only cropped). Keep in step with tux_hat.cpp.
SIDE_FILE, SIDE_RECT, SIDE_ATTACH = "santahat/big/stand.png", (10, 3, 45, 28), (21.6, 19.5)
BACK_FILE, BACK_RECT, BACK_ATTACH = "santahat/big/climb-0.png", (11, 9, 39, 44), (14.0, 28.0)

HIDDEN, SIDE, BACK = 0, 1, 2

# Whole families without a usable head: growing (a transition of a split second) and the game-over pose.
HIDE_FAMILIES = {"grow", "grow_climb", "grow_slide", "grow_swim", "gameover"}
# Tumbling frames where head and body cannot be told apart.
HIDE_FRAMES = {
    "big/backflip-1", "big/backflip-2", "big/backflip-3", "big/backflip-4", "big/backflip-5",
    "big/buttjump-6", "big/buttjump-7",
    "big/slide_jump-0", "big/slide_jump-1", "big/slide_jump-2", "big/slide_jump-3", "big/slide_jump-4",
    "small/slide_jump-0", "small/slide_jump-1", "small/slide_jump-2", "small/slide_jump-3", "small/slide_jump-4",
}
# Back view (climbing): the hat is the one drawn from behind, on top of the head.
BACK_FAMILIES = {"climb"}
# Hand-placed frames: name -> (x, y, angle). Curled-up ducking: the hat sits on the shoulders.
MANUAL = {
    "big/duck-2": (37.0, 54.0, 12.0),
    "big/duck-3": (37.0, 49.0, 12.0),
    "big/duck-4": (38.0, 47.0, 12.0),
}


def components(mask, w, h):
    seen = [[False] * w for _ in range(h)]
    out = []
    for y in range(h):
        for x in range(w):
            if mask[y][x] and not seen[y][x]:
                q = deque([(x, y)])
                seen[y][x] = True
                pts = []
                while q:
                    cx, cy = q.popleft()
                    pts.append((cx, cy))
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        nx, ny = cx + dx, cy + dy
                        if 0 <= nx < w and 0 <= ny < h and mask[ny][nx] and not seen[ny][nx]:
                            seen[ny][nx] = True
                            q.append((nx, ny))
                out.append(pts)
    return out


def centroid(c):
    return (sum(p[0] for p in c) / len(c), sum(p[1] for p in c) / len(c))


def find_head(path):
    """(eye_x, eye_y, beak_angle_degrees) or None."""
    im = Image.open(path).convert("RGBA")
    w, h = im.size
    px = im.load()
    white = [[False] * w for _ in range(h)]
    orange = [[False] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 160:
                continue
            hh, s, v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
            if v > 0.82 and s < 0.18:
                white[y][x] = True
            if 0.07 < hh < 0.17 and s > 0.55 and v > 0.45:
                orange[y][x] = True
    eyes = [c for c in components(white, w, h) if 2 <= len(c) <= 50]
    beaks = [c for c in components(orange, w, h) if len(c) >= 14]
    best = None
    for e in eyes:
        ec = centroid(e)
        for b in beaks:
            bc = centroid(b)
            if math.hypot(ec[0] - bc[0], ec[1] - bc[1]) < 22 and (best is None or ec[1] < best[0][1] - 1):
                best = (ec, bc)
    if not best:
        return None
    (ex, ey), (bx, by) = best
    return ex, ey, math.degrees(math.atan2(by - ey, bx - ex))


def top_of_head(path):
    """Back view: (x, y) of the top of the head (the first rows of the silhouette)."""
    im = Image.open(path).convert("RGBA")
    a = im.split()[3].load()
    w, h = im.size
    top = next(y for y in range(h) if any(a[x, y] > 128 for x in range(w)))
    xs = [x for y in range(top, top + 6) for x in range(w) if a[x, y] > 128]
    return sum(xs) / len(xs), top + 8


def family(name):
    return re.sub(r"-\d+$", "", name.split("/")[1])


def index(name):
    return int(re.search(r"-(\d+)$", name).group(1))


def compute():
    frames = {}
    for d in ("big", "small"):
        for f in sorted(glob.glob(os.path.join(TUX, d, "*.png"))):
            name = d + "/" + os.path.basename(f)[:-4]
            frames[name] = f
    neutral = None
    heads = {n: find_head(f) for n, f in frames.items()}
    ex0, ey0, ang0 = heads["big/stand-0"]
    table = {}
    for name, path in frames.items():
        fam = family(name)
        if fam in HIDE_FAMILIES or name in HIDE_FRAMES:
            table[name] = (0.0, 0.0, 0.0, HIDDEN)
        elif fam in BACK_FAMILIES:
            x, y = top_of_head(path)
            table[name] = (x, y, 0.0, BACK)
        elif name in MANUAL:
            x, y, a = MANUAL[name]
            table[name] = (x, y, a, SIDE)
        elif heads[name]:
            ex, ey, ang = heads[name]
            tilt = max(-40.0, min(40.0, (ang - ang0) * 0.5))
            table[name] = (ex, ey, tilt, SIDE)
        else:
            table[name] = None
    # Blinking frames have no visible eye: keep the hat where the previous frame had it.
    for name in list(table):
        if table[name] is None:
            fam = family(name)
            i = index(name)
            prev = None
            for j in range(i - 1, -1, -1):
                cand = table.get(name.rsplit("-", 1)[0] + "-" + str(j))
                if cand:
                    prev = cand
                    break
            if prev is None:
                nxt = table.get(name.rsplit("-", 1)[0] + "-" + str(i + 1))
                prev = nxt
            table[name] = prev if prev else (0.0, 0.0, 0.0, HIDDEN)
    return frames, table


def render_inc(table):
    lines = [
        "// Generated by tools/tux_hat_anchors.py from data/images/creatures/tux. Do not edit by hand.",
        "// { frame, x, y, angle (degrees, clockwise), mode (0 hidden, 1 side hat, 2 back hat) }",
        "// x and y are in the unflipped frame image; for a left-facing action x is mirrored and the angle negated.",
    ]
    for name in sorted(table):
        x, y, a, m = table[name]
        lines.append('{"%s.png", %.1ff, %.1ff, %.1ff, %d},' % (name, x, y, a, m))
    return "\n".join(lines) + "\n"


def hat_images():
    side = Image.open(os.path.join(TUX, SIDE_FILE)).convert("RGBA").crop(SIDE_RECT)
    back = Image.open(os.path.join(TUX, BACK_FILE)).convert("RGBA").crop(BACK_RECT)
    return side, back


def compose(path, entry, side, back, flip=False):
    im = Image.open(path).convert("RGBA")
    w, h = im.size
    pad = 30
    bg = Image.new("RGBA", (w + 2 * pad, h + 2 * pad), (120, 160, 200, 255))
    if flip:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    bg.alpha_composite(im, (pad, pad))
    x, y, a, m = entry
    if m == HIDDEN:
        return bg
    hat, att = (side, SIDE_ATTACH) if m == SIDE else (back, BACK_ATTACH)
    if flip:
        x = w - x
        hat = hat.transpose(Image.FLIP_LEFT_RIGHT)
        att = (hat.width - att[0], att[1])
        a = -a
    R = 60
    c = Image.new("RGBA", (2 * R, 2 * R), (0, 0, 0, 0))
    c.alpha_composite(hat, (int(R - att[0]), int(R - att[1])))
    c = c.rotate(-a, resample=Image.BICUBIC, center=(R, R))
    bg.alpha_composite(c, (int(round(pad + x - R)), int(round(pad + y - R))))
    return bg


def preview(frames, table, outdir):
    os.makedirs(outdir, exist_ok=True)
    side, back = hat_images()
    for d in ("big", "small"):
        names = sorted((n for n in table if n.startswith(d + "/")), key=lambda n: (family(n), index(n)))
        for start in range(0, len(names), 48):
            chunk = names[start:start + 48]
            ims = [compose(frames[n], table[n], side, back) for n in chunk]
            cw, ch = max(i.width for i in ims), max(i.height for i in ims)
            cols = 8
            rows = (len(ims) + cols - 1) // cols
            sheet = Image.new("RGBA", (cols * cw, rows * ch), (0, 0, 0, 255))
            dr = ImageDraw.Draw(sheet)
            for i, (n, im) in enumerate(zip(chunk, ims)):
                sheet.paste(im, ((i % cols) * cw, (i // cols) * ch))
                dr.text(((i % cols) * cw + 2, (i // cols) * ch + 2), n.split("/")[1], fill=(255, 255, 0, 255))
            sheet.save(os.path.join(outdir, "%s_%d.png" % (d, start // 48)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", metavar="DIR")
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    frames, table = compute()
    text = render_inc(table)
    if args.preview:
        preview(frames, table, args.preview)
    if args.check:
        if not os.path.exists(OUT) or open(OUT).read() != text:
            print("src/object/tux_hat_anchors.inc is out of date; run tools/tux_hat_anchors.py", file=sys.stderr)
            return 1
        return 0
    with open(OUT, "w") as f:
        f.write(text)
    print("wrote", OUT, len(table), "frames")
    return 0


if __name__ == "__main__":
    sys.exit(main())
