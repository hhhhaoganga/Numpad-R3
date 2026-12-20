from pathlib import Path
from PIL import Image
import struct
import os

root = Path(__file__).resolve().parents[2] / "build/host/build"
out = Image.new("RGB", (756, 667), "#131E39")
for i, n in enumerate(("home", "wave", "ripple", "pc", "pet", "badge")):
    data = (root / (n + ".raw")).read_bytes()
    assert len(data) == 153600
    im = Image.new("RGB", (240, 320))
    im.putdata(
        [
            ((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)
            for (c,) in struct.iter_unpack(">H", data)
        ]
    )
    out.paste(im, (9 + i % 3 * 249, 9 + i // 3 * 329))
out.resize((1512, 1334), Image.Resampling.NEAREST).save(
    Path(os.environ.get("STUDIO_LAB", root)) / "R3-Studio.png"
)
