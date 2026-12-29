# -*- coding: utf-8 -*-
"""1:1 internal component layout view for Bruce C3 case."""
from case_geom import *


def draw_internal(ax, ox, oy, compact=True):
    # outer body + cavity
    draw_outer(ax, ox, oy, lw=1.7)
    rr(ax, ox + WALL, oy + WALL, W - 2 * WALL, H - 2 * WALL, INNER_R,
       ec=GRAY, lw=0.55, ls=(0, (2.5, 2.0)), z=6)
    # ---- OLED module ----
    mx, my = MOD['x'], MOD['y']
    rr(ax, ox + mx, oy + my, MOD['w'], MOD['h'], 0.8, fc=BLUE_L, ec=BLUE, lw=1.0, z=6)
    gx, gy = GLASS['x'], GLASS['y']
    rr(ax, ox + gx, oy + gy, GLASS['w'], GLASS['h'], 0.8, fc=WHITE, ec=BLUE, lw=0.8, z=7)
    rr(ax, ox + ACT['x'], oy + ACT['y'], ACT['w'], ACT['h'], 0.3,
       ec=BLUE, lw=0.45, ls=(0, (2, 2)), z=8)
    # 4-pin header along the top edge of the module PCB
    pin_xs = [mx + MOD['w'] / 2 + (i - 1.5) * 2.54 for i in range(4)]
    for px in pin_xs:
        circ(ax, ox + px, oy + my + 1.45, 0.48, fc='#ffd54f', ec=BLUE, lw=0.45, z=9)
    T(ax, ox + mx + MOD['w'] / 2, oy + my + 3.35, 'GND   VCC   SCL   SDA', size=2.8,
      color=BLUE, ha='center', va='center', z=9)
    T(ax, ox + mx + MOD['w'] / 2, oy + my + 10.6, 'OLED 0.96"', size=5.0, color=BLUE,
      ha='center', va='center', weight='bold', z=9)
    T(ax, ox + mx + MOD['w'] / 2, oy + my + 13.3, '128×64  I2C', size=3.6, color=BLUE,
      ha='center', va='center', z=9)

    # ---- 3 tactile buttons on the right ----
    for k, yb in enumerate(BTN_YS):
        rr(ax, ox + BTN_X - BTN_SW / 2, oy + yb - BTN_SW / 2, BTN_SW, BTN_SW, 0.6,
           fc=RED_L, ec=RED, lw=0.9, z=6)
        circ(ax, ox + BTN_X, oy + yb, BTN_HOLE_R, fc=WHITE, ec=RED, lw=0.9,
             ls=(0, (1.8, 1.3)), z=9)
        circ(ax, ox + BTN_X, oy + yb, 1.25, fc=RED_L, ec=RED, lw=0.55, z=9)
    for sym, yb in zip(('▲', '●', '▼'), BTN_YS):
        T(ax, ox + 34.6, oy + yb, sym, size=4.8, color=RED, ha='center', va='center', z=10)
    T(ax, ox + 34.6, oy + 4.3, 'PREV', size=3.1, color=RED, ha='center', va='center', z=10)
    T(ax, ox + 34.6, oy + 14.0, 'SEL', size=3.1, color=RED, ha='center', va='center', z=10)
    T(ax, ox + 34.6, oy + 23.3, 'NEXT', size=3.1, color=RED, ha='center', va='center', z=10)

    # ---- battery ----
    bx, by = BAT['x'], BAT['y']
    rr(ax, ox + bx, oy + by, BAT['w'], BAT['h'], BAT['r'], fc=ORANGE_L, ec=ORANGE,
       lw=1.1, z=6)
    T(ax, ox + bx + 20, oy + by + 5.4, 'АККУМ  LiPo', size=4.9, color=ORANGE,
      ha='center', va='center', weight='bold', z=9)
    T(ax, ox + bx + 20, oy + by + 9.1, '40×20×6 мм  (~500 мА·ч)', size=3.7, color=ORANGE,
      ha='center', va='center', z=9)
    T(ax, ox + bx + 20, oy + by + 12.5, 'провода → TP4056 (B+ / B−)', size=3.4, color=ORANGE,
      ha='center', va='center', z=9)
    T(ax, ox + bx + BAT['w'] - 1.6, oy + by + 2.3, '+', size=5.2, color=ORANGE,
      ha='center', va='center', weight='bold', z=10)
    T(ax, ox + bx + BAT['w'] - 1.6, oy + by + BAT['h'] - 2.3, '−', size=5.6, color=ORANGE,
      ha='center', va='center', weight='bold', z=10)

    # ---- ESP32-C3 SuperMini (USB-C down, component side toward viewer) ----
    cx, cy = C3['x'], C3['y']
    rr(ax, ox + cx, oy + cy, C3['w'], C3['h'], 1.0, fc=GREEN_L, ec=GREEN, lw=1.0, z=6)
    for i in range(8):
        yy = c3_pin_y(i)
        circ(ax, ox + cx + 0.85, oy + yy, 0.46, fc='#fff59d', ec=GREEN, lw=0.45, z=9)
        circ(ax, ox + cx + C3['w'] - 0.85, oy + yy, 0.46, fc='#fff59d', ec=GREEN, lw=0.45, z=9)
        T(ax, ox + cx + 1.55, oy + yy, C3_PINS_L[i], size=2.85, color='#1b5e20',
          ha='left', va='center', z=10)
        T(ax, ox + cx + C3['w'] - 1.55, oy + yy, C3_PINS_R[i], size=2.85, color='#1b5e20',
          ha='right', va='center', z=10)
    T(ax, ox + cx + C3['w'] / 2 + 1.05, oy + cy + 9.1, 'ESP32-C3', size=4.0, color=GREEN,
      ha='center', va='center', weight='bold', rot=90, z=8)
    T(ax, ox + cx + C3['w'] / 2 - 1.45, oy + cy + 9.1, 'SuperMini', size=3.3, color=GREEN,
      ha='center', va='center', rot=90, z=8)
    rr(ax, ox + cx + C3['w'] / 2 - C3['usb_w'] / 2, oy + cy + C3['h'] - C3['usb_h'],
       C3['usb_w'], C3['usb_h'], 0.8, fc='#cfd8dc', ec='#455a64', lw=0.65, z=10)
    T(ax, ox + cx + C3['w'] / 2, oy + cy + C3['h'] - C3['usb_h'] / 2, 'USB-C', size=2.9,
      color='#263238', ha='center', va='center', z=11)

    # ---- TP4056 module (USB-C down) ----
    tx, ty = TP['x'], TP['y']
    rr(ax, ox + tx, oy + ty, TP['w'], TP['h'], 0.8, fc=PURPLE_L, ec=PURPLE, lw=1.0, z=6)
    # 4 solder pads at the top edge
    pad_xs = [tx + 2.3, tx + 5.0, tx + TP['w'] - 5.0, tx + TP['w'] - 2.3]
    for px in pad_xs:
        rr(ax, ox + px - 0.7, oy + ty + 0.75, 1.4, 1.4, 0.25, fc='#ffd54f', ec=PURPLE,
           lw=0.45, z=9)
    T(ax, ox + tx + 3.65, oy + ty + 3.55, 'B+  B−', size=3.0, color=PURPLE,
      ha='center', va='center', z=10)
    T(ax, ox + tx + TP['w'] - 3.65, oy + ty + 3.55, 'OUT+ OUT−', size=3.0, color=PURPLE,
      ha='center', va='center', z=10)
    T(ax, ox + tx + TP['w'] / 2 + 0.3, oy + ty + 10.6, 'TP4056', size=5.0, color=PURPLE,
      ha='center', va='center', weight='bold', rot=90, z=8)
    T(ax, ox + tx + TP['w'] / 2 - 2.4, oy + ty + 10.6, 'Type-C + защита', size=3.2,
      color=PURPLE, ha='center', va='center', rot=90, z=8)
    rr(ax, ox + tx + TP['w'] / 2 - TP['usb_w'] / 2, oy + ty + TP['h'] - TP['usb_h'],
       TP['usb_w'], TP['usb_h'], 0.8, fc='#cfd8dc', ec='#455a64', lw=0.65, z=10)
    T(ax, ox + tx + TP['w'] / 2, oy + ty + TP['h'] - TP['usb_h'] / 2, 'USB-C', size=2.9,
      color='#263238', ha='center', va='center', z=11)
