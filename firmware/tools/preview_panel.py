from pathlib import Path
import struct
import sys
from PIL import Image

r = Path(__file__).resolve().parents[2] / "build/host/build"


def photo(name):
    d = (r / (name + ".raw")).read_bytes()
    assert len(d) == 153600
    im = Image.new("RGB", (240, 320))
    im.putdata(
        [
            ((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)
            for (c,) in struct.iter_unpack(">H", d)
        ]
    )
    return im


out = Image.new("RGB", (3 * 240 + 4 * 9, 338), "#111b36")
for j, name in enumerate(["home", "calc", "pc"]):
    out.paste(photo(name), (9 + 249 * j, 9))
out.resize((1512, 676), Image.Resampling.NEAREST).save(
    Path(sys.argv[1]) if len(sys.argv) > 1 else r / "R3-Panel.png"
)
