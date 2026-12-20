"""Validate the R3 image pair before packaging or starting a DFU session."""

from pathlib import Path
import hashlib
import re
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = ROOT / "firmware/build/Release/Numpad_R3.hex"
BASE, SIZE, MAP, APP, LIMIT = 0x08000000, 0x80000, 0x4000, 0xC000, 0x60000
VECTOR_SIZE = 102 * 4


def require(ok, message):
    if not ok:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def descriptor():
    source = (ROOT / "firmware/USB_DEVICE/App/usbd_custom_hid_if.c").read_text(encoding="utf8")
    body = source.split("CUSTOM_HID_ReportDesc_FS[", 1)[1].split("};", 1)[0]
    return bytes(
        int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})\b", re.sub(r"/\*.*?\*/", "", body, flags=re.S))
    )


def validate(raw, rom):
    require(APP < len(rom) <= LIMIT, "Invalid application size")
    expected = bytearray(b"\xff" * len(rom))
    seen = bytearray(len(rom))
    high = entry = None
    done = False
    for line in raw.decode("ascii").splitlines():
        require(line.startswith(":") and not done, "Invalid HEX layout")
        b = bytes.fromhex(line[1:])
        n, off, kind = struct.unpack_from(">BHB", b)
        data = b[4:-1]
        require(n == len(data) and sum(b) % 256 == 0, "HEX checksum/length")
        if kind == 4 and n == 2 and not off:
            high = int.from_bytes(data, "big") << 16
        elif kind == 5 and n == 4 and not off and entry is None:
            entry = int.from_bytes(data, "big")
        elif kind == 1 and not n and not off:
            done = True
        else:
            require(kind == 0 and high is not None, "Invalid HEX record")
            start = high + off - BASE
            end = start + n
            require(
                0 <= start < end <= VECTOR_SIZE or APP <= start < end <= len(rom),
                "Write outside R3 partitions",
            )
            require(not any(seen[start:end]), "Overlapping HEX")
            seen[start:end] = b"\1" * n
            expected[start:end] = data
    require(
        done and all(seen[:VECTOR_SIZE]) and seen[APP] and seen[-1] and expected == rom, "HEX/BIN mismatch"
    )
    sp, pc = struct.unpack_from("<II", rom)
    require(sp == 0x20020000 and pc == entry and pc != 0, "Invalid stack/reset vector")
    for v in struct.unpack_from("<101I", rom, 4):
        require(not v or (v & 1 and BASE + APP < v < BASE + len(rom)), "Bad vector")
    d = descriptor()
    require(len(d) == 128 and rom.count(d) == 1, "HID descriptor mismatch")


def load(path):
    raw = path.read_bytes()
    rom = path.with_suffix(".bin").read_bytes()
    validate(raw, rom)
    return raw, rom


if __name__ == "__main__":
    file = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT
    raw, rom = load(file)
    print("PASS: HEX/BIN, 102 vectors, bounds, preserved partitions, HID. End:", hex(BASE + len(rom)))
    print("SHA256", sha(raw))
