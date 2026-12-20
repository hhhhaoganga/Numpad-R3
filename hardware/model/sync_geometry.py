from pathlib import Path
import json
import math
import hashlib
import re
import zipfile

q = Path(__file__).resolve().parent
pcb = q.parent / "pcb"
with zipfile.ZipFile(pcb / "Numpad-R3-EDA.zip") as eda:
    src = eda.read(next(name for name in eda.namelist() if name.endswith("/pcb/PCB1.epcb2")))
rows = [
    (json.loads(line.split("||")[0]), json.loads(line.split("||")[1].rstrip("|")))
    for line in src.decode("utf8").splitlines()
    if "||" in line
]
refs = {v["parentId"]: v["value"] for k, v in rows if k["type"] == "ATTR" and v["key"] == "Designator"}
comp = {refs[k["id"]]: v for k, v in rows if k["type"] == "COMPONENT"}
pads = json.loads((q / "eda_pads.json").read_text("utf8"))["out"]
fs = json.loads((q / "footprint_reference.json").read_text("utf8"))
assert len(fs) == len(comp) == len(pads) == 82

with zipfile.ZipFile(pcb / "Numpad-R3-Gerber.zip") as gerber:
    drill = gerber.read("Drill_NPTH_Through.DRL").decode().splitlines()
dims = {}
holes = []
for line in drill:
    if m := re.fullmatch(r"T(\d+)C([\d.]+)", line):
        dims[m[1]] = float(m[2])
    elif m := re.fullmatch(r"T(\d+)", line):
        diam = dims[m[1]]
    elif m := re.fullmatch(r"X([-\d.]+)Y([-\d.]+)", line):
        holes.append((diam, [float(m[1]), float(m[2])]))

for f in fs:
    r = f["ref"]
    c = comp[r]
    old = f["xy"]
    f["xy"] = new = [round(c[k] * 0.0254, 4) for k in ("x", "y")]
    delta = [a - b for a, b in zip(new, old)]

    def offs(a):
        return [round(x + d, 5) for x, d in zip(a, delta)]

    f["box"] = [offs(a) for a in f["box"]]
    pool = pads[r][:]
    maxerr = 0
    if r == "U1":
        f["pads"] = [p for p in f["pads"] if p["num"]]  # R2-only paste aperture array
    for p in f["pads"]:
        if r == "J3" and not p["num"]:
            diameter, xy = min((v for v in holes if v[0] < 1), key=lambda v: math.dist(v[1], offs(p["xy"])))
            p["xy"] = xy
            p["dr"] = [diameter] * 2
            continue
        xy = offs(p["xy"])
        near = [a for a in pool if a[0] == p["num"]]
        v = min(near, key=lambda a: math.dist(xy, [a[1] * 0.0254, a[2] * 0.0254]))
        pool.remove(v)
        actual = [round(x * 0.0254, 5) for x in v[1:3]]
        maxerr = max(maxerr, math.dist(actual, xy))
        p["xy"] = actual
        p["net"] = v[4] or ("unconnected" if p["num"] else "")
        # Include solder land extents in the component envelope while retaining body margin.
        if c["layerId"] == 2:
            th = math.radians(p["rot"])
            w, h = p["s"]
            hx = (abs(w * math.cos(th)) + abs(h * math.sin(th))) / 2
            hy = (abs(w * math.sin(th)) + abs(h * math.cos(th))) / 2
            (x0, y1), (x1, y0) = f["box"]
            x, y = actual
            f["box"] = [[min(x0, x - hx), max(y1, y + hy)], [max(x1, x + hx), min(y0, y - hy)]]
    if f["type"] == "KeyLight":
        for p in f["pads"]:
            if not p["num"]:
                dia, xy = min(
                    (v for v in holes if abs(v[0] - p["dr"][0]) < 0.01),
                    key=lambda v: math.dist(v[1], p["xy"]),
                )
                assert math.dist(xy, p["xy"]) < 0.003
                p["xy"] = xy
    assert not pool and maxerr < (0.003 if f["type"] in ("Socket20", "KeyLight") else 0.45), (
        r,
        maxerr,
        len(pool),
    )
    print(r, new, "max pad discrepancy", round(maxerr, 5))
out = q.parents[1] / "build/cad"
out.mkdir(parents=True, exist_ok=True)
(out / "r3.json").write_text(json.dumps(fs, separators=(",", ":")), encoding="utf8")
print("EDA PCB SHA-256", hashlib.sha256(src).hexdigest())
