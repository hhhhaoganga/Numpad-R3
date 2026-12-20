"""Offline A/B. Build each ripple_trace against its matching panel sources."""

from pathlib import Path
import sys
from PIL import Image, ImageDraw, ImageFont
from functools import lru_cache

root = Path(__file__).resolve().parents[1]


def trace(tag):
    out = []
    for line in (root / "build" / ("ripple-" + tag + ".txt")).read_text().splitlines():
        t, b, *colors = line.split()
        out.append((int(t), int(b), [int(x, 16) for x in colors]))
    assert len(out) == 130
    return out


v1, v2 = trace("v1"), trace("v2")
assert [r[:2] for r in v1] == [r[:2] for r in v2]
assert all(a == b for a, b in zip(v1[:18], v2[:18]))
assert v2[18][2][0] and not v1[18][2][0]
assert not any(v2[-1][2])
assert not any(v1[-1][2])
navy = "#14213E"
yellow = "#FFDC32"
white = "#FFFEF7"
paper = "#F7F5EC"
keys = [
    ("Num", 0, 0, 0, 1, 1),
    ("/", 1, 0, 1, 1, 1),
    ("×", 2, 0, 2, 1, 1),
    ("−", 3, 0, 3, 1, 1),
    ("7", 0, 1, 4, 1, 1),
    ("8", 1, 1, 5, 1, 1),
    ("9", 2, 1, 6, 1, 1),
    ("4", 0, 2, 8, 1, 1),
    ("5", 1, 2, 9, 1, 1),
    ("6", 2, 2, 10, 1, 1),
    ("+", 3, 1, 11, 1, 2),
    ("1", 0, 3, 12, 1, 1),
    ("2", 1, 3, 13, 1, 1),
    ("3", 2, 3, 14, 1, 1),
    ("0", 0, 4, 16, 2, 1),
    (".", 2, 4, 18, 1, 1),
    ("Enter", 3, 3, 19, 1, 2),
]
S = 2
W, H = 610, 482


@lru_cache(None)
def face(size, f):
    return ImageFont.truetype("C:/Windows/Fonts/" + f, size * S)


def frame(n):
    im = Image.new("RGB", (W * S, H * S), paper)
    d = ImageDraw.Draw(im)

    def box(x, y, w, h, r, fill, outline=None, width=1):
        d.rounded_rectangle(
            tuple(round(k * S) for k in (x, y, x + w, y + h)), r * S, fill, outline, width=width * S
        )

    def text(x, y, s, size, ink, font="msyhbd.ttc"):
        d.text((x * S, y * S), s, font=face(size, font), fill=ink, anchor="mm")

    t, press, _ = v1[n]
    box(0, 0, W, 60, 0, navy)
    box(24, 14, 57, 32, 5, yellow)
    text(52, 30, "R3", 20, navy, "seguibl.ttf")
    text(160, 29, "按键涟漪对比", 21, white)
    text(536, 30, "固件仿真", 15, yellow)
    for side, tr in enumerate((v1, v2)):
        ox = 35 + side * 296
        text(ox + 122, 88, ["原版  /  只保留最后一次", "新版  /  各自扩散"][side], 17, navy)
        box(ox + 4, 117, 244, 300, 12, navy)
        box(ox, 113, 244, 300, 12, white, navy, 2)
        box(ox + 7, 120, 230, 286, 7, navy)
        for i, (label, col, row, bit, w, h) in enumerate(keys):
            x = ox + 13 + col * 56
            y = 126 + row * 56
            w = w * 56 - 6
            h = h * 56 - 6
            q = tr[n][2][i]
            grb = [(q >> 8) & 255, (q >> 16) & 255, q & 255]
            down = press & (1 << bit)
            color = tuple(int(37 + 219 * (c / 240) ** 0.54) for c in grb) if q else (40, 49, 72)
            box(x, y, w, h, 5, color)
            if down:
                box(x - 1, y - 1, w + 2, h + 2, 6, None, yellow, 3)
            text(
                x + w / 2,
                y + h / 2 + (1 if down else -1),
                label,
                13 if len(label) > 2 else 19,
                navy if sum(color[k] * z for k, z in enumerate([0.3, 0.59, 0.11])) > 146 else white,
                "segoeuib.ttf",
            )
    stage = "7 → 3" if t < 980 else "7 → 7" if t < 1920 else "0 + ×" if t < 2900 else "4 → 5 → 6 → +"
    text(83, 448, "输入", 14, navy)
    text(194, 447, stage, 16, navy, "segoeuib.ttf")
    box(321, 444, 216, 7, 3, "#D7DBE2")
    box(321, 444, 3 + 213 * n / 129, 7, 3, "#255FE4")
    return im.resize((W, H), Image.Resampling.LANCZOS)


frames = [frame(n) for n in range(len(v1))]
# A fixed palette keeps static regions from shimmering across frames.
atlas = Image.new("RGB", (W * 4, H * 5))
for i in range(20):
    atlas.paste(frames[5 + i * 6], (W * (i % 4), H * (i // 4)))
pal = atlas.quantize(256)
seq = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
seq[0].save(
    sys.argv[1], save_all=True, append_images=seq[1:], duration=40, loop=0, disposal=1, optimize=False
)
print("PASS: 130 frames, same single wave, different second key, full decay")
