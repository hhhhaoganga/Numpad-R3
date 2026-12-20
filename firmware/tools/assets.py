from pathlib import Path
from PIL import Image

base = Path(__file__).resolve().parents[1]
p = base / "tools/crest-source.png"
im = Image.open(p).convert("RGBA")
im = im.crop(im.getbbox())
im.thumbnail((184, 178), Image.Resampling.LANCZOS)
bg = Image.new("RGB", im.size, "white")
bg.paste(im, (0, 0), im)
w, h = bg.size
with (base / "App/crest.h").open("w") as f:
    f.write(f"enum {{ CW={w},CH={h} }};\nstatic const uint16_t crest[CH][CW]={{\n")
    for y in range(h):
        vals = []
        for x in range(w):
            r, g, b = bg.getpixel((x, y))
            vals.append(str(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)))
        f.write("{" + ",".join(vals) + "},\n")
    f.write("};\n")
print("crest", p.name, w, h)
