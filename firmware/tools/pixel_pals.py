"""Pack the user's four pixel sprites. Each character shares two poses, with sparse eye overlays."""

from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter, ImageEnhance
import numpy as np

src = Path(__file__).resolve().parent
base = src.parent
(base / "build").mkdir(exist_ok=True)
sheet = Image.open(src / "pets-source.jpg").convert("RGB")
# Positions in the original JPG, not the resized LCD.
# Silhouette, curved lash line and blush, drawn in sheet coordinates.
# The silhouettes follow the hairline rather than blanking a round patch
# in the middle of the eye (which would leave a second, open eyelid).
eyes = [
    [
        (
            [
                (166, 165),
                (170, 159),
                (180, 156),
                (187, 160),
                (191, 169),
                (190, 178),
                (178, 180),
                (171, 175),
            ],
            [(169, 169), (174, 171), (182, 170), (188, 166)],
            (182, 177),
        ),
        (
            [
                (213, 153),
                (217, 145),
                (227, 140),
                (241, 140),
                (249, 144),
                (245, 150),
                (244, 164),
                (234, 166),
                (221, 162),
            ],
            [(216, 155), (223, 157), (235, 155), (244, 149)],
            (236, 163),
        ),
    ],
    [
        (
            [
                (640, 164),
                (647, 158),
                (659, 153),
                (668, 155),
                (673, 160),
                (669, 177),
                (654, 179),
                (644, 175),
            ],
            [(641, 169), (650, 171), (661, 168), (669, 163)],
            (658, 176),
        ),
        (
            [
                (696, 150),
                (708, 145),
                (716, 145),
                (721, 150),
                (721, 157),
                (716, 167),
                (705, 168),
                (696, 164),
            ],
            [(698, 158), (705, 159), (713, 157), (720, 153)],
            (708, 166),
        ),
    ],
    [
        (
            [
                (165, 587),
                (170, 581),
                (176, 577),
                (183, 578),
                (188, 584),
                (189, 595),
                (182, 598),
                (174, 596),
                (169, 592),
            ],
            [(166, 587), (172, 590), (181, 590), (186, 586)],
            (181, 596),
        ),
        (
            [
                (208, 577),
                (212, 569),
                (222, 565),
                (237, 565),
                (243, 571),
                (238, 579),
                (237, 590),
                (219, 590),
                (215, 581),
            ],
            [(211, 577), (218, 580), (229, 579), (239, 573)],
            (228, 588),
        ),
    ],
    [
        (
            [(618, 598), (622, 593), (632, 591), (640, 596), (643, 609), (628, 610), (621, 607)],
            [(618, 601), (624, 603), (633, 602), (639, 599)],
            (634, 609),
        ),
        (
            [(668, 590), (674, 583), (685, 580), (696, 582), (696, 591), (686, 596), (672, 596)],
            [(670, 589), (679, 591), (688, 589), (695, 586)],
            (684, 597),
        ),
    ],
]
boxes = [
    [(43, 32, 407, 429), (36, 32, 390, 298)],
    [(483, 22, 860, 429), (496, 22, 853, 290)],
    [(49, 469, 405, 869), (36, 469, 386, 731)],
    [(489, 462, 870, 869), (490, 462, 841, 725)],
]


def crop_sprite(k):
    img = sheet.copy()
    d = ImageDraw.Draw(img)
    # Remove the brand emblems locally. Keep the original matte and shading.
    for x, y, u, v in [
        [(33, 53, 118, 151), (73, 140, 111, 156)],
        [(770, 84, 850, 193), (770, 183, 797, 198)],
        [],
        [(754, 545, 817, 606)],
    ][k]:
        d.rectangle((x, y, u, v), fill="white")
    if k == 0:
        # Restore the embroidered apron with a sampled patch of the plain fabric.
        img.paste(img.crop((215, 273, 243, 294)), (215, 296))
    if k == 1:
        d.polygon([(771, 184), (796, 189), (795, 198), (775, 198), (768, 194)], fill="white")
    # Opaque paper background. Never substitute alpha for light details.
    return img


images = [crop_sprite(i) for i in range(4)]


def prepare(k, close):
    left, t, r, b = boxes[k][close]
    im = images[k].crop((left, t, r, b))
    w, h = im.size
    W = round(w * 172 / h)
    H = 172
    assert W <= 240 and H == 172
    im = im.resize((W, H), Image.Resampling.LANCZOS)
    im = ImageEnhance.Color(im).enhance(1.08).filter(ImageFilter.UnsharpMask(0.85, 95, 5))
    im = im.quantize(colors=60, dither=Image.Dither.NONE).convert("RGB")
    px = np.array(im)
    px[px.min(2) > 247] = 255
    im = Image.fromarray(px)
    shut = im.copy()
    d = ImageDraw.Draw(shut)

    def xy(point):
        x, y = point
        return (round((x + 0.5 - left) * W / w - 0.5), round((y + 0.5 - t) * H / h - 0.5))

    skin = ("#ffe7ed", "#fff0f4", "#ffe7de", "#ffebf6")[k]
    ink = ("#201740", "#332047", "#502022", "#322059")[k]
    for mask, lash, cheek in eyes[k]:
        d.polygon([xy(pt) for pt in mask], fill=skin)
        x, y = xy(cheek)
        u = 3 if close else 2
        d.line((x - u, y, x + u, y), fill="#ffbaca", width=2 if close else 1)
        line = [xy(pt) for pt in lash]
        d.line([(x, y - 1) for x, y in line], fill="#f5c7d1", width=2 if close else 1)
        d.line(line, ink, width=2 if close else 1)
        if not close:
            d.line([line[1], line[2]], ink, width=2)
    return im, shut


pal = []
ids = []
rows = []
blinks = []
spec = []
out = Image.new("RGB", (240 * 4, 350), "#ffffff")
for k in range(4):
    for v in range(2):
        im, b = prepare(k, v)
        w, h = im.size
        data = list(im.get_flattened_data())
        shut = list(b.get_flattened_data())
        cols = sorted((set(data) | set(shut)) - {(255, 255, 255)})
        cmap = {(255, 255, 255): 0, **{c: j + 1 for j, c in enumerate(cols)}}
        spec.append((w, len(pal), len(rows), len(blinks)))
        pal += [0] + [(r >> 3) << 11 | (g >> 2) << 5 | (bl >> 3) for r, g, bl in cols]
        for y in range(h):
            row = [cmap[c] for c in data[y * w : (y + 1) * w]]
            start = next((i for i, c in enumerate(row) if c), 0)
            n = len(row) - next((i for i, c in enumerate(row[::-1]) if c), len(row)) - start
            rows.append((len(ids), start, n))
            ids += row[start : start + n]
            for x in range(w):
                i = y * w + x
                if data[i] != shut[i]:
                    blinks.append((x, y, cmap[shut[i]]))
        assert not blinks or blinks[-1][1] < 112  # blink lookup limit in panel/apps/pet.c
        blinks.append((0, 255, 0))
        out.paste(im, (k * 240 + (240 - w) // 2, (1 - v) * 176))
with (base / "App/pet_art.h").open("w") as f:
    f.write("/* Adapted from the user-provided pixel sprite sheet; see ART-CREDITS.md. */\n")
    for name, t, arr in [
        ("pet_palette", "uint16_t", pal),
        ("pet_tex", "uint8_t", ids),
        ("pet_offset", "uint32_t", [a for a, b, c in rows]),
        ("pet_ranges", "uint8_t", [i for _, b, c in rows for i in (b, c)]),
        ("pet_lids", "uint8_t", [i for v in blinks for i in v]),
        ("pet_spec", "uint16_t", [i for v in spec for i in v]),
    ]:
        f.write(f"static const {t} {name}[]={{\n")
        for i in range(0, len(arr), 40):
            f.write(",".join(map(str, arr[i : i + 40])) + ",\n")
        f.write("};\n")
print("pixels:", len(ids), "lids", len(blinks))
out.resize((1920, 700), 0).save(base / "build/characters.png")
