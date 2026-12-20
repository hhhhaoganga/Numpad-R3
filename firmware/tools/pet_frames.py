"""从与键盘共用的渲染器取四个确定的相位，离线生成动画讲解插图。"""

from pathlib import Path
import ctypes as c
from PIL import Image

root = Path(__file__).resolve().parents[2]
paint = c.CDLL(str(root / "build/host/R3Screen.dll")).Paint
paint.argtypes = [c.c_char_p, c.c_int, c.c_void_p]
paint.restype = c.c_int
strip = Image.new("RGB", (4 * 240 + 3 * 8, 320), "#f7f6ef")
for i, (phase, action, left, minute) in enumerate(
    [(0, 0, 0, 675), (12, 0, 0, 675), (17, 1, 6, 675), (29, 0, 0, 1410)]
):
    head = bytes([4, 0, 1, 0, 1, 3, 30, 100, 1, 8]) + bytes(6)
    data = head + bytes(
        [0, 75 if action else 40, 55, 50, 0, phase, action, left, minute % 256, minute // 256, 1, 0]
    )
    frame = c.create_string_buffer(240 * 320 * 4)
    if not paint(data, len(data), frame):
        raise RuntimeError("invalid snapshot")
    strip.paste(Image.frombytes("RGB", (240, 320), frame.raw, "raw", "BGRX"), (248 * i, 0))
strip.save(root / "docs/pet-frames.png")
