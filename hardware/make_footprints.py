# -*- coding: utf-8 -*-
"""Generate the custom footprints for the Bruce C3 carrier PCB (KiCad 10).

Run with KiCad's Python:
    "C:\\Program Files\\KiCad\\10.0\\bin\\python.exe" hardware/make_footprints.py
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
PRETTY = os.path.join(HERE, "footprints", "BruceC3.pretty")
os.makedirs(PRETTY, exist_ok=True)


def fmt(v):
    return ("%.4f" % v).rstrip("0").rstrip(".")


def fp_line(x1, y1, x2, y2, layer="F.SilkS", width=0.12):
    return (f'\t(fp_line\n\t\t(start {fmt(x1)} {fmt(y1)})\n\t\t(end {fmt(x2)} {fmt(y2)})\n'
            f'\t\t(stroke\n\t\t\t(width {width})\n\t\t\t(type solid)\n\t\t)\n'
            f'\t\t(layer "{layer}")\n\t)\n')


def fp_rect(x1, y1, x2, y2, layer="F.SilkS", width=0.12):
    return (fp_line(x1, y1, x2, y1, layer, width) + fp_line(x2, y1, x2, y2, layer, width) +
            fp_line(x2, y2, x1, y2, layer, width) + fp_line(x1, y2, x1, y1, layer, width))


def fp_text(kind, text, x, y, layer="F.SilkS", size=1.0, thickness=0.15, hide=False):
    h = "\t\t(hide yes)\n" if hide else ""
    return (f'\t(property "{kind}" "{text}"\n\t\t(at {fmt(x)} {fmt(y)} 0)\n'
            f'\t\t(layer "{layer}")\n{h}'
            f'\t\t(effects\n\t\t\t(font\n\t\t\t\t(size {fmt(size)} {fmt(size)})\n'
            f'\t\t\t\t(thickness {fmt(thickness)})\n\t\t\t)\n\t\t)\n\t)\n')


def pad_tht(num, x, y, size=1.7, drill=1.0, shape="circle"):
    return (f'\t(pad "{num}" thru_hole {shape}\n\t\t(at {fmt(x)} {fmt(y)})\n'
            f'\t\t(size {fmt(size)} {fmt(size)})\n\t\t(drill {fmt(drill)})\n'
            f'\t\t(layers "*.Cu" "*.Mask")\n\t\t(remove_unused_layers no)\n\t)\n')


def footprint(name, descr, tags, attr, body, ref_at=(0, -14), val_at=(0, 14)):
    out = [f'(footprint "{name}"\n', '\t(version 20260206)\n', '\t(generator "BruceC3")\n',
           '\t(layer "F.Cu")\n', f'\t(descr "{descr}")\n', f'\t(tags "{tags}")\n']
    out.append(fp_text("Reference", "REF**", ref_at[0], ref_at[1], "F.SilkS", 1.0, 0.15))
    out.append(fp_text("Value", name, val_at[0], val_at[1], "F.Fab", 1.0, 0.15, hide=True))
    out.append('\t(property "Datasheet" ""\n\t\t(at 0 0 0)\n\t\t(layer "F.Fab")\n\t\t(hide yes)\n'
               '\t\t(effects\n\t\t\t(font\n\t\t\t\t(size 1 1)\n\t\t\t\t(thickness 0.15)\n\t\t\t)\n\t\t)\n\t)\n')
    out.append(f'\t(attr {attr})\n\t(duplicate_pad_numbers_are_jumpers no)\n')
    out.append(body)
    out.append(')\n')
    path = os.path.join(PRETTY, name + ".kicad_mod")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("".join(out))
    print("wrote", path)


# ---------------------------------------------------------------- ESP32-C3 SuperMini socket
# Origin = centre of the 18 x 22.5 mm module.  Two 1x8 female headers, 2.54 mm pitch,
# 16.30 mm row spacing.  Left column (top -> bottom): 0,1,2,3,4,3V3,GND,5V
# Right column (top -> bottom): 21,20,10,9,8,7,6,5
esp_body = []
esp_pads = []
left = ["0", "1", "2", "3", "4", "3V3", "GND", "5V"]
right = ["21", "20", "10", "9", "8", "7", "6", "5"]
for i in range(8):
    y = -8.89 + i * 2.54
    shape = "rect" if i == 0 else "circle"
    esp_body.append(pad_tht(left[i], -8.15, y, 1.7, 1.0, shape))
    esp_body.append(pad_tht(right[i], 8.15, y, 1.7, 1.0, "circle"))
# module body outline (front silk) and USB-C end
esp_body.append(fp_rect(-9.0, -11.25, 9.0, 11.25, "F.SilkS", 0.15))
esp_body.append(fp_rect(-4.5, 8.05, 4.5, 11.25, "F.SilkS", 0.12))
esp_body.append(fp_line(-4.5, 8.05, 4.5, 8.05, "F.SilkS", 0.12))
esp_body.append(fp_rect(-9.5, -11.75, 9.5, 11.75, "F.CrtYd", 0.05))
# pin-1 marker
esp_body.append(fp_line(-9.8, -10.05, -9.8, -7.73, "F.SilkS", 0.2))
footprint("ESP32-C3_SuperMini_Socket",
          "Socket for ESP32-C3 SuperMini module, 2x8 pin 2.54 mm, 16.3 mm row spacing; origin at module centre",
          "ESP32-C3 SuperMini socket 2x8 2.54", "through_hole", "".join(esp_body),
          ref_at=(0, -12.6), val_at=(0, 13.0))

# ---------------------------------------------------------------- OLED 0.96" SSD1306 socket
# Origin = centre of the 27.5 x 27.5 mm OLED module PCB.
# 4-pin header along top edge, 2.54 mm pitch, order GND, VCC, SCL, SDA.
oled_body = []
oled_names = ["GND", "VCC", "SCL", "SDA"]
for i, nm in enumerate(oled_names):
    x = -3.81 + i * 2.54
    oled_body.append(pad_tht(nm, x, -12.30, 1.7, 1.0, "rect" if i == 0 else "circle"))
oled_body.append(fp_rect(-13.75, -13.75, 13.75, 13.75, "F.SilkS", 0.15))
oled_body.append(fp_rect(-13.0, -9.0, 13.0, 9.0, "F.SilkS", 0.12))  # glass outline hint
oled_body.append(fp_rect(-14.25, -14.25, 14.25, 14.25, "F.CrtYd", 0.05))
# pin 1 marker
oled_body.append(fp_line(-4.3, -13.2, -3.3, -13.2, "F.SilkS", 0.2))
footprint("OLED_SSD1306_0.96_Socket",
          "Socket for 0.96 inch SSD1306 I2C OLED module 27.5x27.5 mm, 1x4 pin 2.54 mm at top edge",
          "OLED SSD1306 0.96 I2C 128x64 socket", "through_hole", "".join(oled_body),
          ref_at=(0, -14.6), val_at=(0, 14.5))

# ---------------------------------------------------------------- TP4056 Type-C protection module
# Origin = centre of the 17 x 26 mm module.  Pads at module top edge:
# B+ x=-6.2, B- x=-3.5, OUT+ x=+3.5, OUT- x=+6.2, y=-11.55.
tp_body = []
tp_names = [("B+", -6.2), ("B-", -3.5), ("OUT+", 3.5), ("OUT-", 6.2)]
for i, (nm, x) in enumerate(tp_names):
    tp_body.append(pad_tht(nm, x, -11.55, 2.0, 1.0, "rect" if i == 0 else "circle"))
tp_body.append(fp_rect(-8.5, -13.0, 8.5, 13.0, "F.SilkS", 0.15))
tp_body.append(fp_rect(-4.5, 9.8, 4.5, 13.0, "F.SilkS", 0.12))  # USB-C hint
tp_body.append(fp_rect(-9.0, -13.5, 9.0, 13.5, "F.CrtYd", 0.05))
footprint("TP4056_TypeC_Protection",
          "Socket/pads for TP4056 Type-C LiPo charger module with DW01 protection, 17x26 mm, 4 pads at top edge",
          "TP4056 Type-C charger protection module", "through_hole", "".join(tp_body),
          ref_at=(0, -14.0), val_at=(0, 14.2))

# ---------------------------------------------------------------- Battery wire pads
bat_body = pad_tht("1", 0.0, 0.0, 2.2, 1.1, "rect")
bat_body += pad_tht("2", 3.0, 0.0, 2.2, 1.1, "circle")
bat_body += fp_rect(-1.7, -1.7, 4.7, 1.7, "F.SilkS", 0.15)
bat_body += fp_rect(-2.2, -2.2, 5.2, 2.2, "F.CrtYd", 0.05)
footprint("Battery_Wire_Pads",
          "Solder pads for LiPo battery wires: 1 = BAT+, 2 = BAT- (GND of battery, before protection)",
          "battery LiPo wire pads BAT+ BAT-", "through_hole", "".join(bat_body),
          ref_at=(1.5, -2.9), val_at=(1.5, 2.9))


# ---------------------------------------------------------------- 6x6 tact switch with tighter courtyard
# Copy of Button_Switch_THT:SW_PUSH_6mm_H5mm with a courtyard of 8.5 x 7.0 mm
# (the original 9.5 x 7.5 mm courtyard does not allow 9.25 mm button pitch).
import re as _re
_src = r"C:\Program Files\KiCad\10.0\share\kicad\footprints\Button_Switch_THT.pretty\SW_PUSH_6mm_H5mm.kicad_mod"
_sw = open(_src, encoding="utf-8").read()
_sw = _re.sub(r'\(fp_line\s*\(start[^)]*\)\s*\(end[^)]*\)\s*\(stroke\s*\(width 0\.05\)\s*\(type solid\)\s*\)\s*\(layer "F\.CrtYd"\)\s*\(uuid "[^"]*"\)\s*\)\s*', '', _sw)
_sw = _sw.replace('(footprint "SW_PUSH_6mm_H5mm"', '(footprint "SW_PUSH_6mm_H5mm_C3"', 1)
_sw = _sw.replace('(descr "SW PUSH 6mm H5mm"', '(descr "SW PUSH 6mm H5mm, courtyard 8.5x7.0 mm for 9.25 mm pitch"', 1)
_cy = "".join(fp_line(a, b, c, d, "F.CrtYd", 0.05) for a, b, c, d in
              ((-1.0, -1.25, 7.5, -1.25), (7.5, -1.25, 7.5, 5.75), (7.5, 5.75, -1.0, 5.75), (-1.0, 5.75, -1.0, -1.25)))
_i = _sw.rindex(")")
_sw = _sw[:_i] + _cy + ")\n"
open(os.path.join(PRETTY, "SW_PUSH_6mm_H5mm_C3.kicad_mod"), "w", encoding="utf-8", newline="\n").write(_sw)
print("wrote SW_PUSH_6mm_H5mm_C3")

print("done")
