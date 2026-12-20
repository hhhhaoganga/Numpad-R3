from pathlib import Path  # noqa: E402
import os  # noqa: E402
import sys  # noqa: E402
import json  # noqa: E402
import math  # noqa: E402

bindir = Path(os.environ.get("FREECAD_BIN", Path(sys.executable).parent))
dll = os.add_dll_directory(str(bindir))
sys.path.insert(0, str(bindir))
import FreeCAD as App  # noqa: E402
import Part  # noqa: E402
import MeshPart  # noqa: E402

V = App.Vector
qa = Path(__file__).resolve().parent
out = qa.parents[1] / "build/cad"
out.mkdir(exist_ok=True, parents=True)
fps = json.loads((qa / "r3.json").read_text())
fp = {f["ref"]: f for f in fps}
long = json.loads((qa / "long.json").read_text())


def wire(pts, z):
    vs = [V(x, y, z) for x, y in pts]
    return Part.makePolygon(vs + vs[:1])


def prism(pts, z0, z1):
    return Part.Face(wire(pts, z0)).extrude(V(0, 0, z1 - z0))


def box(x1, x2, y1, y2, z1, z2):
    return Part.makeBox(x2 - x1, y2 - y1, z2 - z1, V(x1, y1, z1))


def cyl(x, y, r, z0, z1):
    return Part.makeCylinder(r, z1 - z0, V(x, y, z0))


def union(shapes):
    return shapes[0].multiFuse(shapes[1:]).removeSplitter() if len(shapes) > 1 else shapes[0]


def cut(s, tools):
    return s.cut(Part.makeCompound(tools)).removeSplitter()


def octrect(x1, x2, y1, y2, c):
    return [
        (x1 + c, y1),
        (x2 - c, y1),
        (x2, y1 + c),
        (x2, y2 - c),
        (x2 - c, y2),
        (x1 + c, y2),
        (x1, y2 - c),
        (x1, y1 + c),
    ]


def loft(rows):
    return Part.makeLoft([wire(shape, z) for z, shape in rows], True, True)


# Dimensions are in millimetres, in the board frame: USB at the left, rear is +Y.
angle = 4.5
rad = math.radians(angle)
sin_a, cos_a = math.sin(rad), math.cos(rad)
base_offset = 0.23
pb, pt, pz = 8.4, 10.0, 15.0
seam = 13.5
screws = [(x, y) for x in (-30.4, 30.4) for y in (-2.16, 101.76)]


def profile(w, front, rear, c):
    return octrect(-w, w, front, rear, c)


def local_z(y, h):
    return (h - base_offset - y * sin_a) / cos_a


def level(points, h):
    return Part.makePolygon([V(x, y, local_z(y, h)) for x, y in points + [points[0]]])


def posed(sh):
    moved = sh.copy()
    moved.rotate(V(0, 0, 0), V(1, 0, 0), angle)
    moved.translate(V(0, 0, base_offset))
    return moved


def floor_loft(rows):
    return Part.makeLoft([level(p, h) for h, p in rows], True, True)


# Constant board-normal split, not a horizontal belt: the roof and the parting
# line descend together towards the front, while the underside sits flat.
split = 5.65
groove = 0.80
reveal_depth = groove  # common groove and window-edge treatment in mm
# Constant-width shell: every decorative change near the ends lives in the YZ
# profile. No octagonal plan outline and no top/bottom chamfer along the sides.
half = 41.10
board_cavity = 39.30
lower_cavity = 38.65
front_top, rear_top = -2.95, 102.60
front_run, rear_run, fall = 4.60, 5.25, 4.00
nose, heel, brow = front_top - front_run, rear_top + rear_run, pz - fall


def yz_board(x, p):
    vs = [V(x, y, z) for y, z in p]
    return Part.makePolygon(vs + vs[:1])


def from_side(w, p):
    return Part.Face(yz_board(-w, p)).extrude(V(2 * w, 0, 0))


def rect(w, f, r):
    return [(-w, f), (w, f), (w, r), (-w, r)]


hood_envelope = from_side(
    half,
    [(nose + 0.39, 0.60), (heel - 0.30, 0.60), (heel, brow), (rear_top, pz), (front_top, pz), (nose, brow)],
)
# The hood passes around the fixed PCB throughout its full installation stroke.
# .30 per side around the bare board; even under the .80 rebate 1.00 of wall
# remains (1.80 on the plain side). Only the stationary tray narrows inward.
inner = prism(rect(board_cavity, -3.02, 102.76), -30.0, seam)
# The USB receptacle protrudes past the left PCB edge: relieve only its bay.
inner = inner.fuse(box(-39.84, 0.0, 85.7, 102.55, -25.0, seam)).removeSplitter()
# The top sidewalls themselves guide the bare PCB; no relief for thin tray fins.
hood = hood_envelope.cut(inner).removeSplitter()


def tab(pad=0):
    # Parallel clearance around the short dropped USB bezel, including its ramps.
    high = split + 0.10
    low = 1.77
    rise = (high - low) / 4.0
    k = math.hypot(1.0, rise)
    dy = pad * (k - 1.0) / rise
    return Part.Face(
        yz_board(
            -44,
            [
                (82.0 - dy, high - pad),
                (86.0 - dy, low - pad),
                (101.6 + dy, low - pad),
                (105.6 + dy, high - pad),
                (109.0, high - pad),
                (109.0, 9.0),
                (79.0, 9.0),
                (79.0, high - pad),
            ],
        )
    ).extrude(V(6.0, 0, 0))


def upper_mask(drop):
    return union([box(-46, 46, -9, 110, split - drop, 19), tab(drop)])


upper_wall = hood.common(upper_mask(0)).removeSplitter()
# A recessed 0.60 mm return behind the entire seam: printed with the upside-down roof,
# not a bridge in the tray. It also frames the TOP of each open window.
return_envelope = prism(rect(half - reveal_depth, nose + 1.05, heel - 0.97), 0.59, split + 0.15)
reveal = hood.common(upper_mask(groove - 0.20)).common(return_envelope).removeSplitter()
deck = upper_wall.fuse(reveal).removeSplitter()
# Flat left/right down to the desk. Only the short front and rear bottom edges
# have a foot bevel. Use planar YZ extrusion rather than a loft around corners.
footF, footR = nose + 0.40, heel - 0.31
zt = split - groove
pan = from_side(
    half,
    [
        (footF + 1.07, local_z(footF + 1.07, 0)),
        (footR - 1.07, local_z(footR - 1.07, 0)),
        (footR, local_z(footR, 1.04)),
        (heel - 0.24, zt),
        (nose + 0.26, zt),
        (footF, local_z(footF, 1.04)),
    ],
)
pocket = Part.makeLoft(
    [level(rect(lower_cavity, -3.05, 102.75), 2.58), wire(rect(lower_cavity, -3.05, 102.75), 11)],
    True,
    True,
)
# At the USB bay keep the same neutral YZ seam with a local relief for the plug.
base = pan.cut(pocket).cut(tab(groove)).removeSplitter()


# A single long parallelogram on either side. The pan is open at the top;
# its two slanted end piers and sill need no long sacrificial printed bridge.
# y,h coordinates measured in board length and vertical height above desk.
def height(y, z):
    return base_offset + y * sin_a + z * cos_a


lf = (26.0, height(26.0, split))
rf = (79.2, height(79.2, split))
lr = (20.95, 3.19)
rr = (71.55, 4.11)


def slope_y(p, q, h):
    return p[0] + (h - p[1]) * (q[0] - p[0]) / (q[1] - p[1])


def yz_wire(x, points):
    return yz_board(x, [(y, local_z(y, z)) for y, z in points])


# Offset straight edges perpendicular to their projected side elevation, not just in Y.
def offsetpoly(poly, d):
    seg = []
    for (a, b), (c, e) in zip(poly, poly[1:] + poly[:1]):
        u, v = c - a, e - b
        mag = math.hypot(u, v)
        seg.append(((a + d * v / mag, b - d * u / mag), (u, v)))

    def cross(a, b):
        return a[0] * b[1] - a[1] * b[0]

    def intersect(first, second):
        (x, y), u = first
        (xx, yy), v = second
        t = cross((xx - x, yy - y), v) / cross(u, v)
        return x + t * u[0], y + t * u[1]

    return [intersect(seg[i - 1], seg[i]) for i in range(len(seg))]


roof = 25.0
p0 = [lr, rr, (slope_y(rf, rr, roof), roof), (slope_y(lf, lr, roof), roof)]


def prism_side(sign, x0, x1, p):
    return Part.Face(yz_wire(sign * x0, p)).extrude(V(sign * (x1 - x0), 0, 0))


for sign in [-1, 1]:
    base = base.cut(prism_side(sign, lower_cavity - 0.25, 44.0, p0)).removeSplitter()
    # A real shoulder: .80 mm wide in elevation and the same .80 mm depth.
    base = base.cut(prism_side(sign, half - reveal_depth, 44.0, offsetpoly(p0, groove))).removeSplitter()
    # At the open window there is no mating edge; extend its recessed top rim
    # the full groove width. The extra lip ends short of the two end piers.
    inset = offsetpoly(p0, -0.28)
    open_top = (
        hood.common(return_envelope)
        .common(upper_mask(groove))
        .common(prism_side(sign, lower_cavity - 0.1, 43.0, inset))
    )
    deck = deck.fuse(open_top).removeSplitter()
# Stationary rebate backing at the old side locators and at the USB mouth.
# A thick pan ledge can lie below the board because it does not travel past it.
# Transfer the low recessed flange only; the top bezel remains a closed port.
for sign in (-1, 1):
    for ya, yb in [(-0.90, 17.6), (81.1, 102.76)]:

        def xrange(a, b):
            return sorted([sign * a, sign * b])

        selector = box(*xrange(37.97, 42.9), ya, yb, -20.0, 10.0)
        flange = selector.cut(upper_mask(0))
        deck = deck.cut(flange).removeSplitter()
        # Seat overlaps the flat bottom sidewall (also at the low, left USB tab).
        # The small longitudinal end gaps are confined within the recessed groove.
        outer_cap = box(*xrange(38.35, half - reveal_depth), ya + 0.26, yb - 0.26, -19, split)
        seatback = outer_cap.common(pan.fuse(box(-43, 43, -8, 109, zt - 0.05, split + 0.01))).cut(
            upper_mask(0.26)
        )
        # Prevent any addition below the nominal pocket / at the bottom plane;
        # retain all of the original external bed bevel and the cable aperture.
        seatback = seatback.common(box(-43, 43, -8, 109, 0.68, split))
        base = base.fuse(seatback).removeSplitter()
# Recessed alignment tongues hide the light gap at the ends, set behind the
# visible seam; the through windows and PCB insertion corridor remain open.
for ym, yp in [(-3.78, -1.99), (101.99, 103.49)]:
    for x in [-21.0, 21.0]:
        base = union([base, box(x - 3.4, x + 3.4, ym, yp, split - 1.13, split + 1.02)])
# Give each tongue a nesting pocket; every slide surface has clearance.
for ym, yp in [(-3.78, -1.99), (101.99, 103.49)]:
    for x in [-21.0, 21.0]:
        deck = deck.cut(
            box(x - 3.65, x + 3.65, ym - 0.27, yp + 0.27, split - groove - 0.03, split + 1.30)
        ).removeSplitter()
# Wide, low load pads support the two PCB side edges. Axial stops on the
# short ends now do the locating; no freestanding 0.21 mm edge fins.
lands = []
keepers = []
for sign in (-1, 1):

    def r(a, b):
        return sorted((sign * a, sign * b))

    for y, span in [(7.0, 5.0), (72.50 if sign < 0 else 90.0, 4.20)]:
        ya, yb = y - span / 2, y + span / 2

        def padface(inner, outer):
            a, b = r(inner, outer)
            return [(a, ya), (b, ya), (b, yb), (a, yb)]

        lo = local_z(y, 2.0) - 0.35
        lands.append(
            loft(
                [
                    (lo, padface(36.2, 38.94)),
                    (3.75, padface(36.2, 38.94)),
                    (pb - 1.30, padface(37.0, 38.94)),
                    (pb, padface(37.0, 38.94)),
                ]
            )
        )
        # Roof pads contact only the top PCB margin; nominal .23 vertical gap.
        keepers.append(box(*r(37.88, 39.50), ya + 0.20, yb - 0.20, pt + 0.23, seam + 0.1))
for y in [0.0, 99.6]:
    for x in (-4.5, 22.8) if y == 0 else (-13.0, 13.0):
        front = y == 0
        ym, yp = (-2.04, 1.03) if front else (99.29, 101.64)
        lands.append(box(x - 2.70, x + 2.70, ym, yp, local_z(y, 2.4) - 0.34, pb))
        # 1.70 thick x 5.4 long, rooted across its whole footprint, 0.30 board gap.
        ym, yp = (-2.00, -0.30) if front else (99.90, 101.60)
        lands.append(box(x - 2.70, x + 2.70, ym, yp, pb - 0.30, pt + 0.34))
for x, y in screws:
    lands.append(cyl(x, y, 2.62, local_z(y, 2.36) - 0.46, 4.70))
    keepers.append(cyl(x, y, 2.04, 4.82, seam + 0.1))
base = union([base] + lands)
base = cut(base, [cyl(x, y, 2.33, 4.78, split + 0.25) for x, y in screws])
# Only the front/rear fastener lands cross the skirt's interior envelope.
deck = cut(deck, [cyl(x, y, 2.88, -22, 4.81) for x, y in screws])
deck = union([deck] + keepers)
deck = cut(deck, [cyl(x, y, 0.81, 4.70, 12.65) for x, y in screws])
base = cut(
    base,
    [cyl(x, y, 1.13, -24, 4.90) for x, y in screws]
    + [cyl(x, y, 2.05, -24, 1.65) for x, y in screws]
    + [cyl(*fp["SW18"]["xy"], 1.70, -24, 3.0)],
)
usb_y = fp["J3"]["xy"][1]
usb_z = 6.901
from math import sqrt  # noqa: E402


def port_wire(x, w, h, r):
    ymin, ymax = usb_y - w / 2, usb_y + w / 2
    zmin, zmax = usb_z - h / 2, usb_z + h / 2

    def p(y, z):
        return V(x, y, z)

    corners = [
        (ymin + r, zmin),
        (ymax - r, zmin),
        (ymax, zmin + r),
        (ymax, zmax - r),
        (ymax - r, zmax),
        (ymin + r, zmax),
        (ymin, zmax - r),
        (ymin, zmin + r),
    ]
    v = [p(*pt) for pt in corners]
    d = r / sqrt(2)
    mid = [
        p(ymax - r + d, zmin + r - d),
        p(ymax - r + d, zmax - r + d),
        p(ymin + r - d, zmax - r + d),
        p(ymin + r - d, zmin + r - d),
    ]
    edges = []
    for k in range(4):
        edges.extend(
            [
                Part.makeLine(v[k * 2], v[k * 2 + 1]),
                Part.Arc(v[k * 2 + 1], mid[k], v[(k * 2 + 2) % 8]).toShape(),
            ]
        )
    return Part.Wire(edges)


def passage(rows):
    return Part.makeLoft([port_wire(*row) for row in rows], True, True)


# The wide outer pocket accepts the moulded shoulder. The smaller inner throat follows the metal plug.
seat = passage(
    [
        (-44.0, 13.5, 6.8, 2.35),
        (-half, 13.5, 6.8, 2.35),
        (-half + 0.34, 12.7, 6.0, 2.0),
        (-39.98, 12.7, 6.0, 2.0),
    ]
)
throat = passage([(-40.02, 10.30, 4.35, 1.43), (-39.70, 9.70, 3.95, 1.25), (-38.90, 9.70, 3.95, 1.25)])

deck = deck.cut(seat).cut(throat).removeSplitter()
base = base.cut(seat).cut(throat).removeSplitter()
keys = [f for f in fps if f["type"] == "KeyLight"]
holes = []
for f in keys:
    x, y = f["xy"]
    r = f["ref"]
    if r in long:
        holes.append(prism([(x + u, y + v) for u, v in long[r]], seam - 0.2, pz + 0.2))
    else:
        holes.append(box(x - 7, x + 7, y - 7, y + 7, seam - 0.2, pz + 0.2))
slot = prism(octrect(-26.20, 26.20, 93.75, 99.81, 0.32), seam - 0.3, pz + 0.2)
deck = cut(deck, holes + [slot])
# Face-down printing: a shallow bevel on the visible edges doubles as lead-in for the socket.
# Hidden anti-flex ribs between key columns; interrupted at long key silhouettes.
ribs = [
    box(x - 0.85, x + 0.85, a, b, seam - 1.0, seam + 0.1)
    for x, a, b in [(-19.05, 19.25, 89.75), (0, 0.65, 89.75), (19.05, 0.65, 89.75)]
]
deck = union([deck] + ribs)
# Open-to-the-interior floor relief. The original outside mounting plane is uncut.
base_plain = base.copy()
left = [(-34.7, 17.0), (-30.2, 11.6), (1.8, 3.9), (4.35, 6.3), (-3.95, 87.9), (-29.7, 95.3), (-34.7, 91.5)]
right = [
    (9.3, 8.2),
    (31.65, 3.9),
    (34.9, 6.8),
    (34.9, 57.4),
    (29.65, 63.9),
    (29.65, 77.3),
    (34.55, 80.6),
    (34.55, 86.9),
    (30.8, 92.0),
    (3.50, 98.3),
    (0.05, 95.2),
]
sculpt_depth = 0.58


def unpose(sh):
    a = sh.copy()
    a.translate(V(0, 0, -base_offset))
    a.rotate(V(0, 0, 0), V(1, 0, 0), -angle)
    return a


floor_stock = 2.58
floor_web = floor_stock - sculpt_depth


# Cut from the *upper* surface of the flat floor, not the desk-facing surface.
# Each tool gets wider towards the interior mouth; no lip, ceiling, or trapped void.
def inside_pocket(poly):
    return unpose(
        loft(
            [
                (floor_web, offsetpoly(poly, -1.38)),
                (floor_stock - 0.16, offsetpoly(poly, -0.24)),
                (floor_stock, poly),
                (floor_stock + 0.035, poly),
            ]
        )
    )


cutters = [inside_pocket(p) for p in (left, right)]
for v in cutters:
    assert posed(v).optimalBoundingBox(False).ZMin >= floor_web - 1e-5
    for keep in lands:
        assert v.common(keep).Volume < 1e-6, "pocket touched a support foot"
    for x, y in [fp["SW18"]["xy"]] + screws:
        assert v.common(cyl(x, y, 3.8 if x == 34.0 else 4.0, -24, 5.0)).Volume < 1e-6
base = cut(base, cutters)
removed_mm3 = base_plain.Volume - base.Volume
assert removed_mm3 > 2400
print(
    "internal floor pockets: from",
    round(base_plain.Volume / 1000, 4),
    "to",
    round(base.Volume / 1000, 4),
    "cm3; removed",
    round(removed_mm3 / 1000, 4),
    "cm3;",
    round(100 * removed_mm3 / base_plain.Volume, 2),
    "%",
    flush=True,
)


# Compare the ENTIRE support face, including the five pre-existing holes, before/after.
def foot_face(part):
    p = posed(part)
    assert abs(p.optimalBoundingBox(False).ZMin) < 1e-5
    fs = [f for f in p.Faces if f.BoundBox.ZMin >= -1e-6 and f.BoundBox.ZMax <= 1e-6]
    assert len(fs) == 1 and len(fs[0].Wires) == 6, (len(fs), [len(f.Wires) for f in fs])
    return fs[0]


f0, f1 = foot_face(base_plain), foot_face(base)
assert f0.cut(f1).Area < 1e-5 and f1.cut(f0).Area < 1e-5
print(
    "desk contact: continuous plane at Z=0, same outline, four screw openings + one reset opening; actual area",
    round(f1.Area, 2),
    "mm2",
    flush=True,
)
# Reference PCB and conservative populated-board envelopes.
rawpcb = box(-39, 39, 0, 99.6, pb, pt)
pcbh = []
for f in fps:
    for pad in f["pads"]:
        d1, d2 = pad["dr"]
        x, y = pad["xy"]
        if min(d1, d2) <= 0:
            continue
        if abs(d1 - d2) < 0.001:
            pcbh.append(cyl(x, y, d1 / 2, pb - 0.1, pt + 0.1))
        else:
            rad = min(d1, d2) / 2
            length = abs(d1 - d2)
            capsule = union(
                [
                    cyl(-length / 2, 0, rad, pb - 0.1, pt + 0.1),
                    box(-length / 2, length / 2, -rad, rad, pb - 0.1, pt + 0.1),
                    cyl(length / 2, 0, rad, pb - 0.1, pt + 0.1),
                ]
            )
            capsule.rotate(V(0, 0, 0), V(0, 0, 1), pad["rot"] + (90 if d2 > d1 else 0))
            capsule.translate(V(x, y, 0))
            pcbh.append(capsule)
pcb = cut(rawpcb, pcbh)
heights = {
    "Reset": 5.3,
    "Crystal3225": 1.4,
    "QFN48": 1.35,
    "SC74A": 1.6,
    "SOT23_5": 1.8,
    "SOD123": 2.0,
    "USB_C": 3.65,
    "C0805": 1.85,
    "C0603": 1.25,
    "C0402": 0.85,
    "R0603": 1.0,
}
back = {}
top_led = []
for f in fps:
    x, y = f["xy"]
    r = f["ref"]
    k = f["type"]
    if k == "Socket20":
        back[r + " solder"] = box(-25.48, 25.48, y - 0.98, y + 0.98, pb - 3.8, pb)
    elif k == "KeyLight":
        pins = [p for p in f["pads"] if p["num"] in ("5", "6") or p["dr"][0] >= 2.9]
        offsets = [p["xy"] for p in pins]
        back[r] = box(
            min(p[0] for p in offsets) - 1.65,
            max(p[0] for p in offsets) + 1.65,
            min(p[1] for p in offsets) - 2.1,
            max(p[1] for p in offsets) + 2.1,
            pb - 3.5,
            pb,
        )
        lp = [p["xy"] for p in f["pads"] if p["num"] in ("1", "2", "3", "4")]
        top_led.append(
            box(
                min(p[0] for p in lp) - 0.55,
                max(p[0] for p in lp) + 0.55,
                min(p[1] for p in lp) - 0.55,
                max(p[1] for p in lp) + 0.55,
                pt,
                pt + 1.9,
            )
        )
    elif f["side"] == "B.Cu":
        (x0, y1), (x1, y0) = f["box"]
        back[r] = box(x0 - 0.15, x1 + 0.15, y0 - 0.15, y1 + 0.15, pb - heights[k], pb)
headers = []
for r in ("J1", "J2"):
    x, y = fp[r]["xy"]
    h = box(-25.4, 25.4, y - 1.27, y + 1.27, pt, pt + 8.5)
    sockets = [
        box(p["xy"][0] - 0.60, p["xy"][0] + 0.60, y - 0.60, y + 0.60, pt + 2.0, pt + 8.7)
        for p in fp[r]["pads"]
        if p["num"]
    ]
    headers.append(cut(h, sockets))
print("desk bbox", posed(base).optimalBoundingBox(False), posed(deck).optimalBoundingBox(False))
print("solid verification", flush=True)
for name, s in [("tray", base), ("deck", deck)]:
    print(name, "shapeValid", s.isValid(), "solids", len(s.Solids), "volume", s.Volume, flush=True)
    assert s.isValid() and len(s.Solids) == 1
case = Part.makeCompound([base, deck])


def ix(a, b):
    return a.common(b).Volume if a.BoundBox.intersect(b.BoundBox) else 0.0


pairs = {
    "case parts": ix(base, deck),
    "board": ix(case, pcb),
    "headers": sum(ix(case, s) for s in headers),
    "LED": sum(ix(case, s) for s in top_led),
}
# Gauge the assembled seam and the bottom window rebate on both flanks. The
# sample at x=41.8 must be air in the groove and material immediately below it.
for sign in (-1, 1):

    def inside(shape, x, y, z):
        return shape.isInside(V(sign * x, y, z), 1e-6, False)

    test_y = 11.0
    assert inside(base, half - reveal_depth - 0.19, test_y, split - 0.39) and not inside(
        case, half - 0.18, test_y, split - 0.39
    )
    assert inside(base, half - 0.18, test_y, split - groove - 0.2) and inside(
        deck, half - 0.18, test_y, split + 0.2
    )
    for y in [33.0, 52.0, 65.0]:
        sill = lr[1] + (y - lr[0]) * (rr[1] - lr[1]) / (rr[0] - lr[0])

        def z(delta):
            return local_z(y, sill + delta)

        assert inside(base, half - reveal_depth - 0.19, y, z(-0.36)) and not inside(
            base, half - 0.18, y, z(-0.36)
        )
        assert inside(base, half - 0.18, y, z(-1.0)) and not inside(
            base, half - reveal_depth - 0.19, y, z(0.30)
        )
    assert inside(deck, half - reveal_depth - 0.20, 52.0, split - groove + 0.04) and not inside(
        deck, half - 0.18, 52.0, split - groove + 0.04
    )
print("groove and side rebate gauges: PASS", flush=True)


# Verify the as-built side faces (not just their design parameters) at both
# top corners, both ends of both chamfers, and along the unchamfered top edges.
def vertex_at(sh, xyz):
    return any((v.Point - V(*xyz)).Length < 1e-5 for v in sh.Vertexes)


for sign in (-1, 1):
    for y, z in [(front_top, pz), (rear_top, pz), (nose, brow), (heel, brow)]:
        assert vertex_at(deck, (sign * half, y, z)), (sign, y, z)
    for y in [1.0, 34.0, 62.0, 98.0]:
        for z in (seam - 0.15, pz - 0.015):
            assert deck.isInside(V(sign * (half - 0.015), y, z), 1e-6, False)
        assert base.isInside(V(sign * (half - 0.015), y, local_z(y, 0.035)), 1e-6, False)
for part in [base, deck]:
    assert abs(part.BoundBox.XLength - 2 * half) < 1e-5
print(
    "90-degree sidewalls / front-rear bevel vertices verified; full width",
    2 * half,
    "front/rear run",
    front_run,
    rear_run,
    "drop",
    fall,
    "mm",
    flush=True,
)


# Inspect positive material spans on finished B-reps, not only declared box widths.
def spans(shape, first, last):
    return sorted(e.Length for e in shape.common(Part.makeLine(first, last)).Edges)


for sign in (-1, 1):
    for y in [7.0, 84.4]:
        zz = split - 0.39
        if sign < 0 and y > 80:
            zz = (split + 0.10) - (y - 82.0) * ((split + 0.10 - 1.77) / 4.0) - 0.52
        a = spans(base, V(37.8 * sign, y, zz), V(42.0 * sign, y, zz))
        assert len(a) == 1 and a[0] >= 1.90, (sign, y, zz, a)
    for y in [7.0, 72.50 if sign < 0 else 90.0]:
        a = spans(base, V(34.0 * sign, y, pb - 0.15), V(42.0 * sign, y, pb - 0.15))
        assert len(a) == 1 and a[0] >= 1.92, a
for y in [0.0, 99.6]:
    for x in (-4.5, 22.8) if y == 0 else (-13.0, 13.0):
        a = spans(base, V(x, y - 2.5, 9.2), V(x, y + 2.5, 9.2))
        assert len(a) == 1 and abs(a[0] - 1.70) < 1e-5, a
for y in [90.0, 94.1, 98.0]:
    a = spans(base, V(-42, y, 1.48), V(-37.5, y, 1.48))
    assert len(a) == 1 and a[0] >= 1.90, a
for x, y, top in [
    (-19.0, 34.0, 2.0),
    (19.0, 45.0, 2.0),
    (-22.0, 72.0, 2.0),
    (18.0, 85.0, 2.0),
    (1.9, 51.0, 2.58),
    (-35.5, 36.0, 2.58),
]:
    sh = posed(base)
    vs = sh.common(Part.makeLine(V(x, y, -2.0), V(x, y, 3.2))).Edges
    assert len(vs) == 1 and abs(vs[0].BoundBox.ZMin) < 1e-6 and abs(vs[0].BoundBox.ZMax - top) < 1e-6, (
        x,
        y,
        [e.BoundBox for e in vs],
    )
print(
    "B-rep gauges PASS: axial stops 1.70; low side shelves 1.94; stationary seam & USB skirt 1.95; pocket floor 2.00 mm",
    flush=True,
)
assert ix(base, cyl(*fp["SW18"]["xy"], 1.50, -20, pb - 5.3)) < 1e-6, "reset tool obstructed"
print("component checks", len(back), flush=True)
for r, c in back.items():
    val = ix(case, c)
    if val > 1e-5:
        pairs[r] = val
# Swept envelope, including the shoulder of a representative cable at full insertion.
shoulder = passage([(-58, 12.0, 5.45, 1.8), (-40.06, 12.0, 5.45, 1.8)])
metal = passage([(-40.07, 8.45, 2.65, 1.15), (-33.7, 8.45, 2.65, 1.15)])
pairs["USB-C metal insertion"] = ix(case, metal)
pairs["cable shoulder insertion"] = ix(case, shoulder)
# An isolated through-opening must have a continuous wall both above and below it.
for x in [-half + 0.07, -half + 0.35, -40.1]:
    assert deck.isInside(V(x, usb_y, usb_z + 3.6), 1e-6, False) and deck.isInside(
        V(x, usb_y, usb_z - 3.6), 1e-6, False
    )

for y in [31.0, 48.0, 68.0]:
    zlow = lr[1] + (y - lr[0]) * (rr[1] - lr[1]) / (rr[0] - lr[0])
    zhigh = lf[1] + (y - lf[0]) * (rf[1] - lf[1]) / (rf[0] - lf[0])
    z = local_z(y, (zlow + zhigh) / 2)
    line = Part.makeCylinder(0.55, 89, V(-44.5, y, z), V(1, 0, 0))
    pairs["side sight line " + str(y)] = ix(case, line)
# The pan shall admit the already soldered PCB from above, not merely contain it at rest.
# All pan surfaces end below the board underside apart from outside-edge locators.
for dz in [0.20, 1.0, 2.0, 4.0, 8.0, 12.0, 20.0]:
    populated = Part.makeCompound([pcb] + list(back.values()) + headers + top_led)
    populated.translate(V(0, 0, dz))
    pairs["populated board insertion " + str(dz)] = ix(base, populated)
# Remove the upper casing along the switch axis in the same direction used for assembly.
for dz in [0.20, 0.45, 0.90, 1.5, 2.8, 4, 5.2, 6.5, 8, 10, 12, 17, 25]:
    top = deck.copy()
    top.translate(V(0, 0, dz))
    pairs["assembly path " + str(dz)] = (
        ix(top, base)
        + ix(top, pcb)
        + sum(ix(top, p) for p in headers)
        + sum(ix(top, p) for p in back.values())
    )

# Exact translational swept volume of the unperforated board (conservative;
# there are no case posts through PCB holes) during the entire hood lift.
pairs["PCB edge full stroke"] = ix(deck, box(-39.0, 39.0, 0.0, 99.6, pb - 25.0, pt))
print("overlap mm3", pairs, flush=True)
if pairs["case parts"] > 1e-5:
    for vol in deck.common(base).Solids:
        print("collision", vol.BoundBox, vol.Volume, flush=True)
assert max(pairs.values()) < 1e-5
doc = App.newDocument("NumpadR3")
doc.License = "MIT"
doc.LicenseURL = "https://opensource.org/license/mit/"


def obj(name, label, solid):
    a = doc.addObject("Part::Feature", name)
    a.Label = label
    a.Shape = posed(solid)
    return a


baseObj = obj("Base", "01 内收底托", base)
deckObj = obj("Deck", "02 包围式上盖 · 17 轴位", deck)
pcbObj = obj("PCB", "R3 板框与定位孔", pcb)
headerObj = obj("Socket", "J1 和 J2 · 高度参考", Part.makeCompound(headers))
keepObj = obj("Keepouts", "底面器件 / 焊脚 · 校核包络", Part.makeCompound(list(back.values())))
ledObj = obj("LED", "正面灯珠 · 校核包络", Part.makeCompound(top_led))
for o in [pcbObj, headerObj, keepObj, ledObj]:
    o.Visibility = False

doc.recompute()
doc.saveAs(str(out / "R3-包围式装配.FCStd"))
Part.export([baseObj, deckObj], str(out / "R3-包围式装配.step"))
for name, part, flip in [("01-内收底托", base, False), ("02-包围式上盖", deck, True)]:
    shape = part.copy() if flip else posed(part)
    if flip:
        shape.rotate(V(0, 0, 0), V(1, 0, 0), 180)
        shape.translate(V(0, 105, pz))
    mesh = MeshPart.meshFromShape(
        Shape=shape, LinearDeflection=0.035, AngularDeflection=0.15, Relative=False
    )
    assert mesh.isSolid() and mesh.isClosed() if hasattr(mesh, "isClosed") else mesh.isSolid()
    mesh.write(str(out / (name + ".stl")))
    print(name, mesh.CountFacets, mesh.isSolid(), mesh.BoundBox, flush=True)

# Optional viewer geometry in the same board-normal coordinate frame as the switch assets.
if target := os.environ.get("WRAP_VIEWER_MESH", str(out / "mesh.json")):
    geo = []
    for label, shape in [("deck", deck), ("base", base), ("pcb", pcb)]:
        vs, fs = shape.tessellate(0.05)
        geo.append(
            dict(
                label=label,
                caseSpec=dict(
                    width=2 * half,
                    sideRebateX=half - reveal_depth,
                    frontRun=front_run,
                    rearRun=rear_run,
                    bevelDrop=fall,
                ),
                v=[[round(v.x, 4), round(v.y, 4), round(v.z, 4)] for v in vs],
                f=fs,
            )
        )
    Path(target).write_text(json.dumps(geo, separators=(",", ":")))
