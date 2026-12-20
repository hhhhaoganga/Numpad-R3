"""Read the R3 PCB Protel export and check switch/diode/LED/HID associations."""

import json
import sys
from pathlib import Path


def main():
    text = Path(sys.argv[1]).read_text(encoding="utf-8-sig")
    lines = [s.strip() for s in text.splitlines()]
    nets = {}
    for i, t in enumerate(lines):
        if t != "(":
            continue
        name = lines[i + 1]
        for row in lines[i + 2 :]:
            if row == ")":
                break
            pin = row.split()[0]
            assert pin not in nets, pin
            nets[pin] = name
    codes = {"Num": 0x53, "/": 0x54, "*": 0x55, "-": 0x56, "+": 0x57, "Enter": 0x58, "0": 0x62, ".": 0x63}
    codes.update({str(i): 0x58 + i for i in range(1, 10)})
    source = Path(__file__).resolve().parents[2] / "shared/protocol/r3.json"
    keys = json.loads(source.read_text(encoding="utf8"))["keys"]
    bindings = [(k["matrix"], k["usage"]) for k in sorted(keys, key=lambda k: k["led"])]
    assert len(bindings) == 17
    wires = {nets[f"SW{i}-1"]: f"SW{i}" for i in range(1, 18)}
    net = "RGB"
    visited = set()
    for idx, (bit, code) in enumerate(bindings):
        sw = wires[net]
        assert sw == next(k["ref"] for k in keys if k["led"] == idx), (sw, idx)
        assert sw not in visited
        visited.add(sw)
        label = lines[lines.index(sw) + 4].split(" / KeyLight")[0]
        row = nets[sw + "-5"]
        key_net = nets[sw + "-6"]
        [diode] = [f"D{j}" for j in range(1, 18) if nets[f"D{j}-2"] == key_net]
        col = nets[diode + "-1"]
        assert (
            row == "ROW" + str(1 + bit // 4) and col == "COL" + str(1 + bit % 4) and code == codes[label]
        ), (sw, row, col, label, bit, code)
        if idx < 16:
            net = nets[sw + "-4"]
    print("PASS: all 17 switch labels, 17 diodes, matrix slots and DIN order match R3 PCB")


if __name__ == "__main__":
    main()
