import os  # noqa: E402
import sys  # noqa: E402
import math  # noqa: E402
import json  # noqa: E402
from pathlib import Path  # noqa: E402

bindir = Path(os.environ.get("FREECAD_BIN", Path(sys.executable).parent))
dll = os.add_dll_directory(str(bindir))
sys.path.insert(0, str(bindir))
import FreeCAD as A  # noqa: E402
import Part  # noqa: E402
from collections import defaultdict  # noqa: E402

V = A.Vector
case = Path(sys.argv[1])
ref = Path(sys.argv[2])
d = A.openDocument(str(next(case.glob("*.FCStd"))))


def un(obj):
    s = obj.Shape.copy()
    s.translate(V(0, 0, -0.23))
    s.rotate(V(0, 0, 0), V(1, 0, 0), -4.5)
    return s


s = un(d.Deck)
pcb = un(d.PCB)
sock = un(d.Socket)
ks = sorted(
    (
        k
        for k in json.loads((Path(__file__).resolve().parent / "r3.json").read_text())
        if k["type"] == "KeyLight"
    ),
    key=lambda k: int(k["ref"][2:]),
)
P = pcb.BoundBox.ZMax
T = s.BoundBox.ZMax
faces = [f for f in s.Faces if abs(f.BoundBox.ZMin - T) < 1e-6 and abs(f.BoundBox.ZMax - T) < 1e-6]
assert len(faces) == 1
face = faces[0]
holes = [w for w in face.Wires if not w.isSame(face.OuterWire)]
slot = [w for w in holes if w.BoundBox.XLength > 45]
assert len(slot) == 1 and len(holes) == 18 and abs(T - P - 5) < 1e-6
edges = s.slice(V(0, 0, 1), T - 0.75)


def wb(f, x, y):
    return next(
        w
        for w in f
        if w.BoundBox.XMin < x < w.BoundBox.XMax
        and w.BoundBox.YMin < y < w.BoundBox.YMax
        and w.BoundBox.XLength < 40
    )


def get_xy(w):
    return [(v.Point.x, v.Point.y) for v in w.Vertexes]


dat = json.loads((Path(__file__).resolve().parent / "long.json").read_text())
read = ref.read_text("gbk", errors="replace").splitlines()
pairs = list(zip(map(str.strip, read[::2]), map(str.strip, read[1::2])))
blocks = []
for k, v in pairs[pairs.index(("2", "ENTITIES")) + 1 :]:
    if k == "0":
        if v == "ENDSEC":
            break
        blocks.append({"type": v})
    else:
        blocks[-1][k] = v
adj = defaultdict(set)
for e in blocks:
    if e["type"] == "LINE":

        def xy(i, j):
            return (round(float(e[i]), 4), round(float(e[j]), 4))

        a = xy("10", "20")
        b = xy("11", "21")
        adj[a].add(b)
        adj[b].add(a)
loops = []
seen = set()
for a in adj:
    if a in seen:
        continue
    stack = [a]
    g = {a}
    while stack:
        n = stack.pop()
        for b in adj[n] - g:
            g.add(b)
            stack.append(b)
    seen |= g
    if len(g) > 25:
        loops.append(g)
assert len(loops) == 3
print("单位 mm；测量对象为R3 成品 FreeCAD 实体；平行 PCB 的局部坐标。")
print(f"成品上盖：单一平面、无凸台。PCB 顶至定位板顶 {T - P:.2f}。")
for k in ks:
    x, y = k["xy"]
    name = k["ref"]
    w = wb(holes, x, y)
    poly = get_xy(w)
    inner = wb(edges, x, y)
    v = get_xy(inner)

    def err(a, b):
        return max(min(math.dist(p, q) for q in b) for p in a)

    origin = [(x + a, y + b) for a, b in (dat.get(name) or [(-7, -7), (7, -7), (7, 7), (-7, 7)])]
    assert (
        len(poly) == len(v) == len(origin)
        and max(err(poly, origin), err(origin, poly), err(v, origin), err(origin, v)) < 1e-5
    ), name
    # Rear corner of 14mm central opening outside all cross-slot windows & ribs.
    a = A.Vector(x + 6.0, y + 7.24, T - 2)
    b = A.Vector(x + 6.0, y + 7.24, T + 0.2)
    ls = s.common(Part.makeLine(a, b)).Edges
    assert len(ls) == 1 and abs(ls[0].Length - 1.5) < 1e-6, name
    if name in dat:
        expected = {"SW16": (19.1445, 9.7835), "SW8": (66.7695, 57.4085), "SW15": (66.7695, 19.3085)}[name]
        g = min(loops, key=lambda poly: min(math.dist(p, expected) for p in poly))
        source = [(a - expected[0] + x, b - expected[1] + y) for a, b in g]
        vv = max(err(source, poly), err(poly, source))
        assert vv < 0.01
        print(
            f"{name}: 2U 中央 14×14，连通卫星轴开口；对照 W17PAD DXF {len(poly)} 顶点，最大平面差 {vv:.4f}。"
        )
print("17/17 轴孔中央名义 14×14；14 个方孔、3 个长键组合孔；17 处板厚 1.50。")
# For XY use the maximum 1U skirt supplied by the user, 2U = 1U + pitch. Do not use viewer cap heights.
r = 0.5 * 18.3
pitch = 19.05
ll = []
for k in ks:
    x, y = k["xy"]
    rx = r + (pitch / 2 if k["ref"] == "SW16" else 0)
    ry = r + (pitch / 2 if k["ref"] in ("SW8", "SW15") else 0)
    ll.append((x - rx, x + rx, y - ry, y + ry))
x0 = min(i[0] for i in ll)
x1 = max(i[1] for i in ll)
y0 = min(i[2] for i in ll)
y1 = max(i[3] for i in ll)
print(f"键帽水平包络（18.30 / 37.35）: x=[{x0:.3f},{x1:.3f}], y=[{y0:.3f},{y1:.3f}]。")
envelope = Part.makeBox(x1 - x0 + 3, y1 - y0 + 3, 13, V(x0 - 1.5, y0 - 1.5, T + 0.00001))
assert envelope.common(s).Volume < 1e-6
bb = face.OuterWire.BoundBox
gap = sock.BoundBox.YMin - y1
slotgap = slot[0].BoundBox.YMin - y1
print(
    f"上盖四周均无高出键面的立壁；键帽外扩 1.50 后与上盖凸起无交叠。平面顶边余宽：左 {x0 - bb.XMin:.3f}，右 {bb.XMax - x1:.3f}，前 {y0 - bb.YMin:.3f}（不是侧壁间隙）。"
)
print(
    f"后排键帽到齐平排母开孔的水平投影 {slotgap:.3f}；到高出板面的排母本体 {gap:.3f}。18.00 宽键帽时到排母本体 {gap + 0.15:.3f}。"
)
print("排母不是上盖立壁。孔形与原定位板相符，不等于确认任意品牌卫星轴钢丝和假轴的实物动态间隙。")
