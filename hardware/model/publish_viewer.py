from pathlib import Path
import numpy as np
import gzip
import json
import base64
import argparse

q = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description="从工程内 CAD 网格和 PCB 坐标生成 Studio 数字孪生")
parser.add_argument("--check", action="store_true")
parser.add_argument("--mesh", type=Path, default=q / "mesh.json")
args = parser.parse_args()
old = q / "元件网格"
fp = json.loads((q / "r3.json").read_text())
byref = {f["ref"]: f for f in fp}
meshes = json.loads(gzip.decompress((old / "meshes.json.gz").read_bytes()))
infos = json.loads((old / "meshinfo.json").read_text())
tree = json.loads((old / "tree.json").read_text())
ids = {n["name"].split("~")[0]: n["meshes"] for n in tree["children"][0]["children"]}
parts = {}
coords = {}
layout = json.loads((q.parents[1] / "shared/protocol/r3.json").read_text(encoding="utf8"))["keys"]


def reg(p):
    return np.asarray(p) - [0, 46.727, 15]


def group(role, col, v, ix):
    v = np.round(reg(v) * 400)
    assert np.abs(v).max() < 32767
    g = parts.setdefault((role, col), [[], [], 0])
    g[0].append(v.astype("<i2"))
    g[1].append(np.asarray(ix).reshape(-1) + g[2])
    g[2] += len(v)


cad = json.loads(args.mesh.read_text())
for m in cad:
    if m["label"] in ("base", "deck", "pcb"):
        group(m["label"], {"base": "a4c1b8", "deck": "cee4dc", "pcb": "1a403c"}[m["label"]], m["v"], m["f"])


def component(source_name, at, angle=0, anchor=None, scale=(1, 1, 1), palette=None):
    items = ids[source_name]
    lo = np.min([infos[i]["lo"] for i in items], 0)
    hi = np.max([infos[i]["hi"] for i in items], 0)
    origin = np.array(anchor if anchor is not None else [*(lo + hi)[:2] / 2, 0.0])
    a = np.deg2rad(angle)
    mat = np.array([[np.cos(a), -np.sin(a), 0], [np.sin(a), np.cos(a), 0], [0, 0, 1.0]])
    for k, i in enumerate(items):
        mesh = meshes[i]
        v = np.array(mesh["attributes"]["position"]["array"]).reshape(-1, 3)
        pos = ((v - origin) * scale) @ mat.T + at
        col = palette(k) if callable(palette) else palette
        group("electronic", col or "92999e", pos, mesh["index"]["array"])


for f in fp:
    name, r, t = f["ref"], f["rot"], f["type"]
    x, y = f["xy"]
    if t == "KeyLight":
        component(
            "KEY_NUM",
            [x, y, 8.4],
            r,
            anchor=[-62.230098, 34.925095, 3.03002],
            palette=lambda k: "33353b" if k == 2 else "a6a9a6",
        )
        continue
    if t == "Socket20":
        body = infos[ids["J1"][0]]
        center = ((np.array(body["lo"]) + body["hi"]) / 2)[:2]
        component(
            "J1",
            [x, y, 10.0],
            r,
            anchor=[*center, body["lo"][2]],
            palette=lambda k: "2d3038" if k == 0 else "c4a365",
        )
        continue
    if t == "USB_C":
        component(
            "USB1",
            [-39.15, 94.1, 8.4],
            90,
            anchor=[-33.65507, 65.59055, 0],
            palette=lambda k: "bfccd2" if k == 0 else "5b6673",
        )
        continue
    if t == "SC74A":
        component("LDO1", [x, y, 8.4], r, palette=lambda k: "33383d" if k == 0 else "9dabb4")
        continue
    if t in ("C0402", "C0603", "C0805", "R0603", "SOD123", "Crystal3225", "QFN48", "SOT23_5", "Reset"):
        src, extra, col = {
            "C0402": ("C13", 0, "c3ae84"),
            "C0603": ("C13", 0, "c3ae84"),
            "C0805": ("C14", 0, "b5a693"),
            "R0603": ("R1", 0, "59606a"),
            "SOD123": ("D1", 90, "3c4246"),
            "Crystal3225": ("X1", 90, "babcc7"),
            "QFN48": ("U1", 0, "30353a"),
            "SOT23_5": ("LDO1", 0, lambda k: "36393e" if k == 0 else "a0a8b0"),
            "Reset": ("RST", 0, lambda k: "29313a" if k == 5 else "a1a9ad"),
        }[t]
        component(
            src,
            [x, y, 8.4],
            r + extra,
            scale=(0.64, 0.63, 0.73) if t == "C0402" else (1, 1, 1),
            palette=col,
        )
    else:
        raise ValueError(t)

meta = {"switches": {}, "leds": [], "headers": {}, "groups": [], "art": {}, "caseSpec": {}}
meta["caseSpec"] = cad[0]["caseSpec"]
meta["art"] = {side: base64.b64encode((q / f"pcb-{side}.png").read_bytes()).decode() for side in "FB"}
meta["switches"] = {}
meta["leds"] = []
# SW12/13/14 的物理顺序是 3/1/2。不能按位号对键帽贴标。
for item in layout:
    key = item["label"]
    f = byref[item["ref"]]
    x, y = f["xy"]
    meta["switches"][key] = [x, round(y - 46.727, 5)]
    x, y = np.mean([p["xy"] for p in f["pads"] if p["num"] in ("1", "2", "3", "4")], axis=0)
    meta["leds"].append([round(x, 5), round(y - 46.727, 5)])
for name in ["J1", "J2"]:
    f = byref[name]
    meta["headers"][name] = {
        "y": round(f["xy"][1] - 46.727, 5),
        "pins": [
            {
                "x": round(p["xy"][0], 3),
                "n": int(p["num"]),
                "net": "NC" if p["net"] == "unconnected" else p["net"],
            }
            for p in f["pads"]
            if p["num"]
        ],
    }
buf = bytearray()
meta["groups"] = []
for (role, col), (vv, ii, n) in parts.items():
    v = np.concatenate(vv)
    ix = np.concatenate(ii)
    assert ix.min() >= 0 and ix.max() < n
    ib = 2 if n < 65536 else 4
    meta["groups"].append([role, col, n, len(ix), len(buf), ib])
    buf += v.tobytes() + ix.astype("<u" + str(ib)).tobytes()

assets = q.parents[1] / "desktop/frontend/public"
out = q.parents[1] / "build/model"
out.mkdir(exist_ok=True, parents=True)
(out / "parts.bin").write_bytes(gzip.compress(buf, compresslevel=8, mtime=0))
(out / "parts.json").write_text(
    json.dumps(meta, ensure_ascii=False, separators=(",", ":")), encoding="utf8"
)
if args.check:
    current = json.loads((assets / "parts.json").read_text(encoding="utf8"))
    for k in current:
        if current[k] != meta[k]:
            raise ValueError(f"Outdated metadata: {k}")
    if meta.keys() != current.keys() or gzip.decompress((assets / "parts.bin").read_bytes()) != buf:
        raise ValueError("Mesh mismatch")
    print("PASS: CAD geometry, component meshes, 17 keys, LEDs, headers and both PCB textures")
print(out, len(buf), "bytes")
