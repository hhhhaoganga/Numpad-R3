from pathlib import Path
import re
import zipfile
from PIL import Image, ImageDraw, ImageFont, ImageChops
from gerbonara import GerberFile
import fitz

q = Path(__file__).resolve().parent
project = q.parents[1] / "build/cad"
project.mkdir(parents=True, exist_ok=True)
z = zipfile.ZipFile(q.parent / "pcb/Numpad-R3-Gerber.zip")
size = (1170, 1494)


def render(ext):
    n = next(n for n in z.namelist() if n.endswith("." + ext))
    f = GerberFile.from_string(z.read(n).decode())
    svg = str(f.to_svg(force_bounds=((-39, 0), (39, 99.6)), fg="white", bg="black"))
    svg = re.sub(r'width="78mm" height="99.6mm"', 'width="1170" height="1494"', svg, 1)
    svg = svg.replace(
        "<g transform=", '<rect x="-39" y="0" width="78" height="99.6" fill="black"/><g transform=', 1
    )
    with fitz.open(stream=svg.encode(), filetype="svg") as doc:
        pix = doc[0].get_pixmap(
            alpha=False, matrix=fitz.Matrix(size[0] / doc[0].rect.width, size[1] / doc[0].rect.height)
        )
        im = Image.frombytes("RGB", (pix.width, pix.height), pix.samples).convert("L").resize(size)
    assert im.getextrema() == (0, 255)
    return im


layers = {k: render(k) for k in ["GTL", "G1", "G2", "GBL", "GTS", "GTO", "GBS", "GBO"]}
for side, exts in [("F", ["GTL", "GTS", "GTO"]), ("B", ["GBL", "GBS", "GBO"])]:
    im = Image.new("RGB", size, "#214746")
    cu, mask, silk = map(layers.get, exts)
    im.paste("#39605a", (0, 0, *size), cu)
    im.paste("#c9ad77", (0, 0, *size), ImageChops.multiply(cu, mask))
    im.paste("#e1ddd1", (0, 0, *size), silk)
    im.save(project / f"pcb-{side}.png")
# Each panel shows one copper artwork, in the same orientation and at the same scale.
font = ImageFont.truetype("C:/Windows/Fonts/msyh.ttc", 21)
title = ImageFont.truetype("C:/Windows/Fonts/msyhbd.ttc", 30)
sheet = Image.new("RGB", (1344, 545), "#f7f5ef")
draw = ImageDraw.Draw(sheet)
draw.text((26, 16), "R3  数字小键盘  /  四层铜图", fill="#182c36", font=title)
for i, (ext, label, color) in enumerate(
    [
        ("GTL", "顶层  ·  局部 +3.3V", "#cf5744"),
        ("G1", "内层 1  ·  GND", "#d7b677"),
        ("G2", "内层 2  ·  +5V", "#70a999"),
        ("GBL", "底层  ·  走线", "#698cb7"),
    ]
):
    board = Image.new("RGB", size, "#1b2632")
    board.paste(color, (0, 0, *size), layers[ext])
    x = 26 + i * 330
    sheet.paste(board.resize((303, 387), Image.Resampling.LANCZOS), (x, 73))
    draw.text((x, 477), label, fill="#182c36", font=font)
sheet.save(project / "R3-四层铜图.png")
