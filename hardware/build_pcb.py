# -*- coding: utf-8 -*-
"""Build the Bruce C3 "Ellen Edition" carrier PCB with KiCad 10 pcbnew.

Board coordinates: origin = top-left corner of the 41 x 85 mm board
(case coordinates minus 2.5 mm in X and Y).  X to the right, Y down,
exactly like the case layout in D:\\bruce_c3\\case.

Run:
    "C:\\Program Files\\KiCad\\10.0\\bin\\python.exe" hardware\\build_pcb.py
"""
import os, math, json, traceback
import pcbnew
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
KFP = r"C:\Program Files\KiCad\10.0\share\kicad\footprints"
CUSTOM = os.path.join(HERE, "footprints", "BruceC3.pretty")
OUT = os.path.join(HERE, "BruceC3_Ellen.kicad_pcb")

MM = pcbnew.FromMM
def V(x, y):
    return pcbnew.VECTOR2I(MM(float(x)), MM(float(y)))
def F(x):
    return round(float(x), 4)

board = pcbnew.BOARD()
board.SetCopperLayerCount(2)

# ------------------------------------------------------------------ nets
NET_NAMES = [
    "GND", "+5V", "3V3", "VBAT+", "VBAT-", "VSYS+", "VIN_BOOST", "SW_NODE",
    "FB", "LED_A", "LED_K", "IR_TX_BASE", "IR_TX", "IR_RX",
    "OLED_SDA", "OLED_SCL", "BTN_PREV", "BTN_NEXT", "BTN_SEL",
]
NETS = {}
for n in NET_NAMES:
    net = pcbnew.NETINFO_ITEM(board, n)
    board.Add(net)
    NETS[n] = net

# ------------------------------------------------------------------ footprints
PADS = {}   # ref -> {padnum: (x, y)}


def _finish_fp(fp, ref, value, pos, rot, back, flip_lr):
    board.Add(fp)
    fp.SetPosition(V(*pos))
    if back:
        fp.Flip(fp.GetPosition(), flip_lr)
    if rot:
        fp.SetOrientationDegrees(rot)
    fp.SetReference(ref)
    fp.SetValue(value)
    fp.Value().SetVisible(False)
    try:
        fp.Reference().SetTextSize(V(0.8, 0.8))
        fp.Reference().SetTextThickness(MM(0.12))
    except Exception:
        pass
    return fp


def add_fp(lib, name, ref, value, pos, rot=0, back=False, flip_lr=True, nets=None,
           mount=None):
    """Load a footprint from a standard library or BruceC3.pretty and place it.
    nets: dict pad_number -> net name.  mount: optional (padnum -> net) for mechanical pads.
    """
    if lib == "BruceC3":
        fp = pcbnew.FootprintLoad(CUSTOM, name)
    else:
        fp = pcbnew.FootprintLoad(os.path.join(KFP, lib + ".pretty"), name)
    if fp is None:
        raise RuntimeError("footprint not found: %s:%s" % (lib, name))
    fp = _finish_fp(fp, ref, value, pos, rot, back, flip_lr)
    pads = {}
    for p in fp.Pads():
        num = p.GetNumber()
        xy = (p.GetPosition().x / 1e6, p.GetPosition().y / 1e6)
        pads.setdefault(num, []).append(xy)
        if nets and num in nets and nets[num]:
            p.SetNet(NETS[nets[num]])
    PADS[ref] = pads
    return fp


# ---- front: sockets / buttons / battery wire pads
add_fp("BruceC3", "OLED_SSD1306_0.96_Socket", "J1", "OLED 0.96 SSD1306 I2C",
       (16.5, 16.25), nets={"GND": "GND", "VCC": "3V3", "SCL": "OLED_SCL", "SDA": "OLED_SDA"})
add_fp("BruceC3", "ESP32-C3_SuperMini_Socket", "J2", "ESP32-C3 SuperMini",
       (11.5, 73.25), nets={
           "0": "BTN_NEXT", "1": "BTN_PREV", "2": None, "3": None, "4": "IR_RX",
           "3V3": "3V3", "GND": "GND", "5V": "+5V",
           "21": None, "20": None, "10": "IR_TX", "9": "OLED_SCL", "8": "OLED_SDA",
           "7": None, "6": "BTN_SEL", "5": None})
# strip None values (pads stay unconnected)
for p in board.FindFootprintByReference("J2").Pads():
    if p.GetNetname() == "":
        pass
add_fp("BruceC3", "TP4056_TypeC_Protection", "J3", "TP4056 Type-C + protection",
       (31.0, 71.5), nets={"B+": "VBAT+", "B-": "VBAT-", "OUT+": "VSYS+", "OUT-": "GND"})
add_fp("BruceC3", "Battery_Wire_Pads", "J4", "LiPo battery wire pads",
       (6.0, 54.8), nets={"1": "VBAT+", "2": "VBAT-"})

for ref, val, pos in (("SW1", "PREV", (34.25, 10.25)),
                      ("SW2", "SEL", (34.25, 19.5)),
                      ("SW3", "NEXT", (34.25, 28.75))):
    add_fp("BruceC3", "SW_PUSH_6mm_H5mm_C3", ref, val, pos, rot=90,
           nets={"1": "BTN_" + val, "2": "GND"})

# ---- back: IR, TSOP, boost, switch
add_fp("LED_THT", "LED_D3.0mm", "D1", "IR LED 940nm 3mm", (6.87, 5.2), back=True,
       nets={"1": "LED_K", "2": "LED_A"})
add_fp("OptoDevice", "Vishay_MINICAST-3Pin", "U2", "TSOP38238", (27.5, 3.4), rot=180,
       back=True, nets={"1": "IR_RX", "2": "GND", "3": "3V3"})
add_fp("Package_TO_SOT_SMD", "SOT-23", "Q1", "MMBT2222A", (4.0, 11.5), rot=180, back=True,
       nets={"1": "IR_TX_BASE", "2": "GND", "3": "LED_K"})
add_fp("Resistor_SMD", "R_0805_2012Metric", "R4", "33R IR LED", (12.4, 6.4), back=True,
       nets={"1": "LED_A", "2": "+5V"})
add_fp("Resistor_SMD", "R_0603_1608Metric", "R3", "1k base", (8.0, 10.0), back=True,
       nets={"1": "IR_TX_BASE", "2": "IR_TX"})
add_fp("Resistor_SMD", "R_0603_1608Metric", "R5", "10k pulldown", (11.2, 11.5), back=True,
       nets={"1": "IR_TX", "2": "GND"})
add_fp("Capacitor_SMD", "C_0603_1608Metric", "C6", "100n TSOP", (25.0, 8.0), back=True,
       nets={"1": "3V3", "2": "GND"})
add_fp("Resistor_SMD", "R_0603_1608Metric", "R6", "10k pullup", (25.0, 11.0), back=True,
       nets={"1": "3V3", "2": "IR_RX"})

add_fp("Button_Switch_SMD", "SW_SPDT_Shouhan_MSK12C02", "SW4", "PWR switch",
       (31.0, 66.5), back=True, nets={"3": "VSYS+", "2": "VIN_BOOST", "1": None})
add_fp("Package_TO_SOT_SMD", "SOT-23-6", "U1", "MT3608", (27.0, 75.5), back=True,
       nets={"1": "SW_NODE", "2": "GND", "3": "FB", "4": "VIN_BOOST", "5": "VIN_BOOST", "6": None})
add_fp("Inductor_SMD", "L_Sunlord_SWPA3015S", "L1", "4.7uH", (27.0, 72.0), back=True,
       nets={"1": "SW_NODE", "2": "VIN_BOOST"})
add_fp("Diode_SMD", "D_SOD-123F", "D2", "SS34", (22.85, 74.4), rot=90, back=True,
       nets={"1": "+5V", "2": "SW_NODE"})
add_fp("Capacitor_SMD", "C_0805_2012Metric", "C1", "10uF VIN", (32.0, 72.0), back=True,
       nets={"1": "VIN_BOOST", "2": "GND"})
add_fp("Capacitor_SMD", "C_0805_2012Metric", "C2", "22uF 5V", (15.0, 76.0), back=True,
       nets={"1": "+5V", "2": "GND"})
add_fp("Resistor_SMD", "R_0603_1608Metric", "R1", "73.2k FB", (34.0, 80.5), back=True,
       nets={"1": "+5V", "2": "FB"})
add_fp("Resistor_SMD", "R_0603_1608Metric", "R2", "10k FB", (37.5, 80.5), back=True,
       nets={"1": "FB", "2": "GND"})

# ------------------------------------------------------------------ board outline
BW, BH, BR = 41.0, 85.0, 2.5


def outline_point(cx, cy, a):
    return (cx + BR * math.cos(a), cy + BR * math.sin(a))


def add_edge_line(x1, y1, x2, y2):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(V(x1, y1)); s.SetEnd(V(x2, y2))
    s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(MM(0.1))
    board.Add(s)


# rounded rectangle as 4 straights + 4 arcs approximated by 12 segments each
seg_pts = []
n = 12
# top-left corner (from left edge to top edge), clockwise in KiCad screen coords
for i in range(n + 1):
    a = math.radians(180 + 90 * i / n)
    seg_pts.append(outline_point(BR, BR, a))
for i in range(n + 1):
    a = math.radians(270 + 90 * i / n)
    seg_pts.append(outline_point(BW - BR, BR, a))
for i in range(n + 1):
    a = math.radians(0 + 90 * i / n)
    seg_pts.append(outline_point(BW - BR, BH - BR, a))
for i in range(n + 1):
    a = math.radians(90 + 90 * i / n)
    seg_pts.append(outline_point(BR, BH - BR, a))
for i in range(len(seg_pts)):
    x1, y1 = seg_pts[i]
    x2, y2 = seg_pts[(i + 1) % len(seg_pts)]
    if abs(x1 - x2) > 1e-6 or abs(y1 - y2) > 1e-6:
        add_edge_line(x1, y1, x2, y2)

# ------------------------------------------------------------------ routing (2-layer maze router)
from autoroute import Router

rpads = []
for fp in board.GetFootprints():
    for p in fp.Pads():
        net = p.GetNetname() or "__npth__"
        sx, sy = p.GetSizeX() / 1e6, p.GetSizeY() / 1e6
        shape = p.GetShape()
        r = max(sx, sy) / 2.0 if shape in (pcbnew.PAD_SHAPE_CIRCLE, pcbnew.PAD_SHAPE_OVAL) \
            else 0.5 * math.hypot(sx, sy)
        npth = p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH
        rpads.append(dict(net=net, x=p.GetPosition().x / 1e6, y=p.GetPosition().y / 1e6, r=r,
                          F=npth or p.IsOnLayer(pcbnew.F_Cu), B=npth or p.IsOnLayer(pcbnew.B_Cu),
                          ref=fp.GetReference(), num=p.GetNumber()))

router = Router(BW, BH, BR, rpads)


def P(ref, num):
    x, y = PADS[ref][num][0]
    return x, y


def _layers(ref, num):
    for rp in rpads:
        if rp["ref"] == ref and rp["num"] == num:
            return ("F" if rp["F"] else "") + ("B" if rp["B"] else "")
    raise KeyError((ref, num))


def pair(ref1, num1, ref2, num2):
    x1, y1 = P(ref1, num1)
    x2, y2 = P(ref2, num2)
    return (x1, y1, x2, y2, _layers(ref1, num1), _layers(ref2, num2))


# net, width, [pairs...]   (pairs are routed in this order; power first)
NET_ROUTES = [
    ("VBAT+", 0.6, [pair("J4", "1", "J3", "B+")]),
    ("VBAT-", 0.6, [pair("J4", "2", "J3", "B-")]),
    ("VSYS+", 0.6, [pair("J3", "OUT+", "SW4", "3")]),
    ("VIN_BOOST", 0.5, [pair("SW4", "2", "L1", "2"), pair("L1", "2", "U1", "5"),
                        pair("U1", "5", "U1", "4"), pair("U1", "4", "C1", "1")]),
    ("SW_NODE", 0.6, [pair("U1", "1", "D2", "2"), pair("D2", "2", "L1", "1")]),
    ("FB", 0.3, [pair("U1", "3", "R1", "2"), pair("R1", "2", "R2", "1")]),
    ("+5V", 0.5, [pair("D2", "1", "C2", "1"), pair("C2", "1", "R1", "1"),
                  pair("C2", "1", "J2", "5V"), pair("J2", "5V", "R4", "2")]),
    ("3V3", 0.45, [pair("J2", "3V3", "J1", "VCC"), pair("J1", "VCC", "U2", "3"),
                   pair("U2", "3", "C6", "1"), pair("C6", "1", "R6", "1")]),
    ("LED_A", 0.5, [pair("D1", "2", "R4", "1")]),
    ("LED_K", 0.5, [pair("D1", "1", "Q1", "3")]),
    ("IR_TX_BASE", 0.3, [pair("Q1", "1", "R3", "1")]),
    ("IR_TX", 0.3, [pair("R3", "2", "R5", "1"), pair("R3", "2", "J2", "10")]),
    ("IR_RX", 0.3, [pair("R6", "2", "U2", "1"), pair("R6", "2", "J2", "4")]),
    ("OLED_SDA", 0.3, [pair("J1", "SDA", "J2", "8")]),
    ("OLED_SCL", 0.3, [pair("J1", "SCL", "J2", "9")]),
    ("BTN_PREV", 0.3, [(34.25, 3.75, 34.25, 10.25, "FB", "FB"), pair("SW1", "1", "J2", "1")]),
    ("BTN_SEL", 0.3, [(34.25, 13.0, 34.25, 19.5, "FB", "FB"), pair("SW2", "1", "J2", "6")]),
    ("BTN_NEXT", 0.3, [(34.25, 22.25, 34.25, 28.75, "FB", "FB"), pair("SW3", "1", "J2", "0")]),
    ("GND", 0.4, [pair("J1", "GND", "J2", "GND")]),
]

ALL_TRACKS = []
ALL_VIAS = []
for net, width, pairs in NET_ROUTES:
    tr, vi = router.route(net, width, pairs)
    print("routed %-11s segs=%2d vias=%d" % (net, len(tr), len(vi)))
    for (layer, ax, ay, bx, by) in tr:
        ALL_TRACKS.append((net, layer, width, ax, ay, bx, by))
    for (vx, vy) in vi:
        ALL_VIAS.append((net, vx, vy))

for (net, layer, width, x1, y1, x2, y2) in ALL_TRACKS:
    tr = pcbnew.PCB_TRACK(board)
    tr.SetStart(V(x1, y1)); tr.SetEnd(V(x2, y2))
    tr.SetWidth(MM(width))
    tr.SetLayer(pcbnew.F_Cu if layer == "F" else pcbnew.B_Cu)
    tr.SetNet(NETS[net])
    board.Add(tr)
for (net, vx, vy) in ALL_VIAS:
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(V(vx, vy))
    v.SetWidth(MM(0.6)); v.SetDrill(MM(0.3))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
    v.SetNet(NETS[net])
    board.Add(v)

# ------------------------------------------------------------------ GND zones
def add_zone(layer, outline_pts, clearance=0.25, min_thickness=0.2):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(NETS["GND"])
    z.SetLocalClearance(MM(clearance))
    z.SetMinThickness(MM(min_thickness))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)
    o = z.Outline()
    o.NewOutline()
    for x, y in outline_pts:
        o.Append(MM(x), MM(y))
    board.Add(z)
    return z

# inset by 0.5 mm from board edge, follow rounded corners roughly
def inset_outline(inset, n=10):
    w, h, r = BW - 2 * inset, BH - 2 * inset, BR - inset
    pts = []
    for i in range(n + 1):
        a = math.radians(180 + 90 * i / n); pts.append((inset + r + r * math.cos(a), inset + r + r * math.sin(a)))
    for i in range(n + 1):
        a = math.radians(270 + 90 * i / n); pts.append((BW - inset - r + r * math.cos(a), inset + r + r * math.sin(a)))
    for i in range(n + 1):
        a = math.radians(0 + 90 * i / n); pts.append((BW - inset - r + r * math.cos(a), BH - inset - r + r * math.sin(a)))
    for i in range(n + 1):
        a = math.radians(90 + 90 * i / n); pts.append((inset + r + r * math.cos(a), BH - inset - r + r * math.sin(a)))
    return pts

add_zone(pcbnew.B_Cu, inset_outline(0.45))
add_zone(pcbnew.F_Cu, inset_outline(0.45))

# ------------------------------------------------------------------ silkscreen: Ellen pixel art
# frame 0 of the embedded boot GIF, 128x64 pixels at 0.25 mm -> 32 x 16 mm,
# placed on the BACK silkscreen under the battery.  Mirror horizontally so it
# reads correctly when the board is viewed from the back (back cover removed).
ART_X0, ART_X1 = 4.5, 36.5
ART_Y0 = 36.0
PIX = 0.25
GIF_PATH = os.path.normpath(os.path.join(HERE, "..", "ellen_boot", "ellen_boot.gif"))
if not os.path.exists(GIF_PATH):
    GIF_PATH = r"D:\bruce_c3\ellen_boot\ellen_boot.gif"
gif = Image.open(GIF_PATH)
gif.seek(0)
_fr = gif.convert("RGBA")
_bg = Image.new("RGBA", _fr.size, (0, 0, 0, 255))
_bg.alpha_composite(_fr)
frame = _bg.convert("L")
W, H = frame.size  # 128 x 64
px = frame.load()


def add_silk_rect(layer, x1, y1, x2, y2, width=0.05, filled=True):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_RECT)
    s.SetStart(V(x1, y1)); s.SetEnd(V(x2, y2))
    s.SetLayer(layer); s.SetWidth(MM(width)); s.SetFilled(filled)
    board.Add(s)


runs = 0
for row in range(H):
    y = ART_Y0 + row * PIX
    col = 0
    while col < W:
        if px[col, row] > 127:
            start = col
            while col < W and px[col, row] > 127:
                col += 1
            # mirrored X for back view: image left -> board right
            bx1 = ART_X1 - col * PIX
            bx2 = ART_X1 - start * PIX
            add_silk_rect(pcbnew.B_SilkS, bx1, y, bx2, y + PIX, 0.05, True)
            runs += 1
        else:
            col += 1
print("Ellen silk runs:", runs)

# ------------------------------------------------------------------ silkscreen texts
def add_text(layer, text, x, y, size=0.8, thickness=0.15, mirrored=False,
             angle=0, bold=False, justify="center"):
    size = max(size, 0.8)
    thickness = max(thickness, 0.15)
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text)
    t.SetPosition(V(x, y))
    t.SetLayer(layer)
    t.SetTextSize(V(size, size))
    t.SetTextThickness(MM(thickness))
    if angle:
        t.SetTextAngleDegrees(angle)
    if mirrored:
        t.SetMirrored(True)
    if bold:
        t.SetBold(True)
    if justify == "left":
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
    elif justify == "right":
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_RIGHT)
    else:
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER)
    board.Add(t)


# front labels (visible from the front when the cover is off)
add_text(pcbnew.F_SilkS, "BRUCE C3", 8.5, 1.4, 0.9, 0.18, bold=True, justify="left")
add_text(pcbnew.F_SilkS, "ELLEN EDITION  v1.0", 21.0, 1.4, 0.7, 0.13, justify="left")
for txt, y in (("PREV", 7.0), ("SEL", 16.25), ("NEXT", 25.5)):
    add_text(pcbnew.F_SilkS, txt, 31.9, y, 0.7, 0.14, angle=90)
add_text(pcbnew.F_SilkS, "BAT+", 6.0, 52.1, 0.8, 0.15)
add_text(pcbnew.F_SilkS, "BAT-", 9.0, 52.1, 0.8, 0.15)

# back labels (mirrored: readable from the back)
add_text(pcbnew.B_SilkS, "BRUCE C3  ·  ELLEN EDITION  ·  REV 1.0", 20.5, 34.3, 1.05, 0.18,
         mirrored=True, bold=True)
add_text(pcbnew.B_SilkS, "B+", 24.6, 57.7, 0.8, 0.15, mirrored=True)
add_text(pcbnew.B_SilkS, "B-", 27.4, 57.7, 0.8, 0.15, mirrored=True)
add_text(pcbnew.B_SilkS, "OUT+", 33.7, 57.7, 0.8, 0.15, mirrored=True)
add_text(pcbnew.B_SilkS, "OUT-", 37.6, 57.7, 0.8, 0.15, mirrored=True)
add_text(pcbnew.B_SilkS, "PWR", 31.0, 63.3, 0.8, 0.15, mirrored=True)
add_text(pcbnew.B_SilkS, "5V BOOST", 11.5, 70.2, 0.8, 0.15, mirrored=True)
add_text(pcbnew.B_SilkS, "IR TX", 5.0, 1.6, 0.8, 0.15, mirrored=True)
add_text(pcbnew.B_SilkS, "IR RX", 31.9, 1.6, 0.8, 0.15, mirrored=True)
add_text(pcbnew.B_SilkS, "github.com/inalivaiko550-eng/bruce-c3-supermini-oled", 20.5, 83.6, 0.8,
         0.15, mirrored=True)

# reference designators: hide on front sockets/buttons (labels already there), place the rest
for ref in ("J1", "J2", "J3", "J4", "SW1", "SW2", "SW3"):
    board.FindFootprintByReference(ref).Reference().SetVisible(False)
REF_POS = {
    "SW4": (37.2, 64.3), "U1": (29.6, 77.6), "U2": (29.3, 4.9), "Q1": (2.0, 13.6),
    "D1": (5.0, 8.3), "D2": (21.2, 78.3), "L1": (23.8, 71.2), "R1": (34.0, 82.2),
    "R2": (37.5, 82.2), "C1": (34.8, 71.2), "C2": (13.0, 74.4), "C6": (27.0, 8.0),
    "R6": (25.0, 12.7), "R3": (8.0, 8.7), "R5": (11.2, 13.1), "R4": (12.4, 8.4),
}
for ref, (rx, ry) in REF_POS.items():
    r = board.FindFootprintByReference(ref).Reference()
    r.SetPosition(V(rx, ry))
    r.SetTextSize(V(0.8, 0.8))
    r.SetTextThickness(MM(0.15))
    r.SetTextAngleDegrees(0)

# ------------------------------------------------------------------ fill zones & save
filler = pcbnew.ZONE_FILLER(board)
filler.Fill(board.Zones())
pcbnew.SaveBoard(OUT, board)
print("saved", OUT, os.path.getsize(OUT))

# dump pad positions for verification
with open(os.path.join(HERE, "_pad_positions.json"), "w", encoding="utf-8") as f:
    json.dump({r: {k: [[round(a, 3), round(b, 3)] for a, b in v] for k, v in d.items()}
               for r, d in PADS.items()}, f, indent=1, ensure_ascii=False)
for ref in ("J1", "J2", "J3", "J4", "SW1", "SW2", "SW3", "SW4", "U1", "U2", "Q1", "D1", "D2", "L1", "R1", "R2", "C1", "C2"):
    print(ref, {k: v for k, v in PADS[ref].items() if k})
