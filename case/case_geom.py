# -*- coding: utf-8 -*-
"""Common geometry/primitives for the printable Bruce C3 case templates."""
import os, math
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon, Circle, FancyArrowPatch

A4W, A4H = 210.0, 297.0
INK = '#111111'; GRAY = '#666666'; LGRAY = '#b5b5b5'
BLUE = '#1565c0'; BLUE_L = '#e3f2fd'
RED = '#d32f2f'; RED_L = '#ffebee'
GREEN = '#2e7d32'; GREEN_L = '#e8f5e9'
ORANGE = '#e65100'; ORANGE_L = '#fff3e0'
PURPLE = '#6a1b9a'; PURPLE_L = '#f3e5f5'
WHITE = '#ffffff'

# ---------------- main dimensions (mm) ----------------
W, H, D, R = 46.0, 90.0, 15.0, 6.0      # outer body: width x height x thickness
WALL, FW, BW = 2.5, 1.5, 1.5             # side/top/bottom wall, front wall, back wall
CAV = D - FW - BW                        # 12 mm cavity depth
INNER_R = 3.5

MOD = dict(x=5.25, y=5.0, w=27.5, h=27.5)       # 0.96" OLED module PCB
GLASS = dict(x=5.65, y=7.2, w=26.7, h=19.26)    # OLED glass
WIN = dict(x=5.6, y=7.1, w=26.8, h=19.4, r=1.2) # window in front panel
ACT = dict(x=8.13, y=11.21, w=21.74, h=11.18)   # visible 128x64 area

BTN_X = 39.0
BTN_YS = (9.5, 18.75, 28.0)     # PREV, SEL, NEXT (top to bottom)
BTN_HOLE_R = 2.0                # front hole diameter 4.0 mm
BTN_SW = 6.0                    # 6x6 mm tactile switch body

BAT = dict(x=3.0, y=36.0, w=40.0, h=20.0, r=2.0, th=6.0)

C3 = dict(x=5.0, y=64.5, w=18.0, h=22.5, usb_w=9.0, usb_h=3.2, pitch=2.54)
C3_PINS_L = ['0', '1', '2', '3', '4', '3V3', 'GND', '5V']
C3_PINS_R = ['21', '20', '10', '9', '8', '7', '6', '5']

TP = dict(x=25.0, y=61.0, w=17.0, h=26.0, usb_w=9.0, usb_h=3.2)

USB_Z0, USB_Z1 = 1.6, 5.0       # USB-C slot in the bottom wall, depth from front face
USB_SLOT_HALF = 5.0             # slot width 10 mm (centres: 14.0 and 33.5)


def c3_pin_y(i):
    return C3['y'] + C3['h'] / 2 + (i - 3.5) * C3['pitch']


# ---------------- drawing primitives ----------------
def pts_rr(x, y, w, h, r, n=18):
    if isinstance(r, (int, float)):
        r = (r, r, r, r)
    tl, tr, br, bl = r
    pts = []
    def arc(cx, cy, rad, a0, a1):
        if rad <= 0:
            pts.append((cx, cy)); return
        for a in np.linspace(math.radians(a0), math.radians(a1), n):
            pts.append((cx + rad * math.cos(a), cy + rad * math.sin(a)))
    arc(x + tl, y + tl, tl, 180, 270)
    arc(x + w - tr, y + tr, tr, 270, 360)
    arc(x + w - br, y + h - br, br, 0, 90)
    arc(x + bl, y + h - bl, bl, 90, 180)
    return pts


def rr(ax, x, y, w, h, r=0, fc='none', ec=INK, lw=1.0, ls='-', z=2, alpha=1.0):
    p = Polygon(pts_rr(x, y, w, h, r), closed=True,
                facecolor=fc, edgecolor=ec, linewidth=lw, linestyle=ls,
                zorder=z, alpha=alpha, joinstyle='round')
    ax.add_patch(p)
    return p


def circ(ax, cx, cy, r, fc='none', ec=INK, lw=1.0, ls='-', z=4, alpha=1.0):
    c = Circle((cx, cy), r, facecolor=fc, edgecolor=ec, linewidth=lw,
               linestyle=ls, zorder=z, alpha=alpha)
    ax.add_patch(c)
    return c


def line(ax, pts, color=INK, lw=0.8, ls='-', z=3, alpha=1.0):
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    ax.plot(xs, ys, color=color, lw=lw, ls=ls, zorder=z, alpha=alpha,
            solid_capstyle='butt', solid_joinstyle='round')


def T(ax, x, y, s, size=6.5, color=INK, ha='left', va='top', weight='normal',
      rot=0, z=8, bbox=False, bg='white', alpha=1.0, lsp=1.15):
    kw = dict(fontsize=size, color=color, ha=ha, va=va, fontweight=weight,
              rotation=rot, zorder=z, alpha=alpha, linespacing=lsp)
    if bbox:
        kw['bbox'] = dict(boxstyle='round,pad=0.14', fc=bg, ec='none', alpha=0.92)
    return ax.text(x, y, s, **kw)


def dim_h(ax, x1, x2, y, text=None, color=GRAY, size=5.2, lw=0.55,
          ext=None, text_off=-0.7, z=7):
    """Horizontal dimension at height y. ext=(y_from, ...) draws extension lines."""
    if ext is not None:
        for yy in ext:
            line(ax, [(x1, yy), (x1, y + (1.2 if y > yy else -1.2))], color=LGRAY, lw=0.4, z=z - 1)
            line(ax, [(x2, yy), (x2, y + (1.2 if y > yy else -1.2))], color=LGRAY, lw=0.4, z=z - 1)
    arr = FancyArrowPatch((x1, y), (x2, y), arrowstyle='<|-|>', mutation_scale=4.0,
                          lw=lw, color=color, shrinkA=0, shrinkB=0, zorder=z)
    ax.add_patch(arr)
    if text is None:
        text = f'{abs(x2 - x1):.1f}'.rstrip('0').rstrip('.')
    T(ax, (x1 + x2) / 2, y + text_off, text, size=size, color=color, ha='center',
      va='bottom', bbox=True, z=z + 1, weight='normal')


def dim_v(ax, y1, y2, x, text=None, color=GRAY, size=5.2, lw=0.55,
          ext=None, text_off=-0.9, z=7, rot=90):
    """Vertical dimension at x. ext=(x_from, ...) draws extension lines."""
    if ext is not None:
        for xx in ext:
            line(ax, [(xx, y1), (x + (1.2 if x > xx else -1.2), y1)], color=LGRAY, lw=0.4, z=z - 1)
            line(ax, [(xx, y2), (x + (1.2 if x > xx else -1.2), y2)], color=LGRAY, lw=0.4, z=z - 1)
    arr = FancyArrowPatch((x, y1), (x, y2), arrowstyle='<|-|>', mutation_scale=4.0,
                          lw=lw, color=color, shrinkA=0, shrinkB=0, zorder=z)
    ax.add_patch(arr)
    if text is None:
        text = f'{abs(y2 - y1):.1f}'.rstrip('0').rstrip('.')
    T(ax, x + text_off, (y1 + y2) / 2, text, size=size, color=color, ha='center',
      va='center', bbox=True, z=z + 1, rot=rot)


def new_page():
    plt.rcParams.update({'font.family': 'DejaVu Sans', 'pdf.fonttype': 42,
                         'ps.fonttype': 42, 'font.size': 7})
    fig = plt.figure(figsize=(A4W / 25.4, A4H / 25.4), dpi=300)
    ax = fig.add_axes([0, 0, 1, 1])
    ax.set_xlim(0, A4W); ax.set_ylim(A4H, 0)
    ax.set_aspect('equal'); ax.axis('off')
    return fig, ax


def page_header(ax, title, subtitle, sheet):
    T(ax, 10, 8.8, title, size=10.2, weight='bold', va='top')
    T(ax, 10, 14.6, subtitle, size=6.6, color=GRAY, va='top')
    T(ax, 200, 8.8, 'A4 · 1:1 · печать 100%', size=7.6, weight='bold', ha='right', color=RED)
    T(ax, 200, 14.2, f'Лист {sheet}', size=6.6, ha='right', color=GRAY)


def ruler(ax, x0, y0, heading='КОНТРОЛЬ МАСШТАБА: проверь линейкой — от 0 до 100 ровно 100 мм'):
    T(ax, x0, y0 - 6.2, heading, size=5.8, color=GRAY, va='bottom')
    line(ax, [(x0, y0), (x0 + 100, y0)], color=INK, lw=0.9)
    for i in range(0, 101, 5):
        hh = 3.2 if i % 10 == 0 else 1.6
        line(ax, [(x0 + i, y0), (x0 + i, y0 - hh)], color=INK, lw=0.7)
        if i % 10 == 0:
            T(ax, x0 + i, y0 + 0.9, str(i), size=5.0, color=INK, ha='center', va='top')
    T(ax, x0 + 103, y0 + 0.4, 'мм  (масштаб 1:1)', size=5.4, color=GRAY, ha='left', va='top')


# ---------------- reusable views ----------------
def draw_outer(ax, ox, oy, lw=1.9, ec=INK, ls='-', z=5, fill='none'):
    return rr(ax, ox, oy, W, H, R, fc=fill, ec=ec, lw=lw, ls=ls, z=z)


def draw_front_panel(ax, ox, oy, guides=True, marks=True):
    """Front panel template: outer cut, OLED window, 3 button holes."""
    draw_outer(ax, ox, oy, lw=1.9)
    # OLED window
    rr(ax, ox + WIN['x'], oy + WIN['y'], WIN['w'], WIN['h'], WIN['r'],
       fc=WHITE, ec=BLUE, lw=1.6, z=6)
    # active area hint (dashed, not for cutting)
    rr(ax, ox + ACT['x'], oy + ACT['y'], ACT['w'], ACT['h'], 0.3,
       ec=BLUE, lw=0.5, ls=(0, (2, 2)), z=7, alpha=0.8)
    # button holes
    for yb in BTN_YS:
        circ(ax, ox + BTN_X, oy + yb, BTN_HOLE_R, fc=WHITE, ec=RED, lw=1.6, z=6)
    if guides:
        # switch footprints dashed (inside the panel, reference only)
        for yb in BTN_YS:
            rr(ax, ox + BTN_X - BTN_SW / 2, oy + yb - BTN_SW / 2, BTN_SW, BTN_SW, 0.6,
               ec=RED, lw=0.45, ls=(0, (1.6, 1.6)), z=7, alpha=0.55)
    if marks:
        T(ax, ox + 19.0, oy + 30.7, 'ОКНО OLED  (не заклеивать)', size=4.2, color=BLUE,
          ha='center', va='center', z=9)
        T(ax, ox + 23.0, oy + 2.4, 'BRUCE  C3', size=4.6, color=LGRAY, ha='center',
          va='center', weight='bold', z=9)


def draw_back_panel(ax, ox, oy, guides=True):
    draw_outer(ax, ox, oy, lw=1.9)
    if guides:
        rr(ax, ox + WALL, oy + WALL, W - 2 * WALL, H - 2 * WALL, INNER_R,
           ec=GRAY, lw=0.5, ls=(0, (2.5, 2)), z=6)
        # battery bay as seen through the back cover (symmetric horizontally)
        rr(ax, ox + BAT['x'], oy + BAT['y'], BAT['w'], BAT['h'], BAT['r'],
           ec=ORANGE, lw=0.7, ls=(0, (2.2, 1.8)), z=6)
        T(ax, ox + 23.0, oy + BAT['y'] + 9.0, 'аккум 40×20×6 (под крышкой)',
          size=4.4, color=ORANGE, ha='center', va='center', z=9)
        T(ax, ox + 23.0, oy + BAT['y'] + 12.2, 'провода — к TP4056 (в зеркале слева)',
          size=3.8, color=ORANGE, ha='center', va='center', z=9)
        T(ax, ox + 23.0, oy + 79.0, 'пунктир — ориентир,\nне обводить', size=4.0, color=GRAY,
          ha='center', va='center', z=9)


def draw_side_view(ax, ox, oy, kind='right', lw=1.9, labels=True):
    """Side profile: body 15 x 90 mm. ox,oy = top-left of the 15x90 rectangle.
    Front face is on the LEFT for kind='right' (button side), on the RIGHT for 'left'."""
    front_left = (kind == 'right')
    # button caps protrude 1.5 mm on the front side (only on button side)
    if kind == 'right':
        for yb in BTN_YS:
            # cap: rounded rectangle 1.5 mm thick, 4.4 mm tall, attached to front face
            rr(ax, ox - 1.5, oy + yb - 2.2, 2.6, 4.4, 0.9, fc=RED_L, ec=RED, lw=1.0, z=6)
    # body profile
    rr(ax, ox, oy, D, H, 2.6, fc='none', ec=INK, lw=lw, z=5)
    if labels:
        if front_left:
            T(ax, ox - 1.9, oy + H / 2, 'ПЕРЕД', size=4.2, color=GRAY, ha='center',
              va='center', rot=90, z=8)
        else:
            T(ax, ox + D + 1.9, oy + H / 2, 'ПЕРЕД', size=4.2, color=GRAY, ha='center',
              va='center', rot=270, z=8)


def draw_top_view(ax, ox, oy, lw=1.9, labels=True):
    """Top view: 46 x 15, front edge at the bottom (y = oy+15)."""
    rr(ax, ox, oy, W, D, 2.6, fc='none', ec=INK, lw=lw, z=5)
    if labels:
        T(ax, ox + W / 2, oy + D / 2, 'ВЕРХ', size=4.6, color=GRAY, ha='center', va='center', z=8)
        T(ax, ox + W / 2, oy + D + 1.4, 'ПЕРЕД (лицо) ↓', size=4.3, color=GRAY, ha='center', va='top', z=8)


def draw_bottom_view(ax, ox, oy, lw=1.9, labels=True, dims=False):
    """Bottom view: 46 x 15, front edge at the TOP (y = oy), back edge at the bottom.
    Shows two USB-C slots near the front edge."""
    rr(ax, ox, oy, W, D, 2.6, fc='none', ec=INK, lw=lw, z=5)
    centers = (C3['x'] + C3['w'] / 2, TP['x'] + TP['w'] / 2)  # 14.0, 33.5
    for cx in centers:
        rr(ax, ox + cx - USB_SLOT_HALF, oy + USB_Z0, 2 * USB_SLOT_HALF, USB_Z1 - USB_Z0, 1.0,
           fc='#dddddd', ec=INK, lw=1.6, z=6)
    if labels:
        T(ax, ox + W / 2, oy - 1.2, 'ПЕРЕД (лицо) ↑', size=4.3, color=GRAY, ha='center', va='bottom', z=8)
        T(ax, ox + centers[0], oy + 8.0, 'USB-C  ESP32-C3', size=4.3, color=GRAY, ha='center', va='center', z=8)
        T(ax, ox + centers[1], oy + 8.0, 'USB-C  TP4056', size=4.3, color=GRAY, ha='center', va='center', z=8)
    if dims:
        # slot widths and centres
        for cx in centers:
            dim_h(ax, ox + cx - USB_SLOT_HALF, ox + cx + USB_SLOT_HALF, oy + D + 6.0, '10', size=4.8,
                  ext=(oy + USB_Z1,))
        dim_h(ax, ox, ox + centers[0], oy + D + 13.0, '14', size=4.8, ext=(oy + D + 1.5,))
        dim_h(ax, ox, ox + centers[1], oy + D + 13.0, '33.5', size=4.8, ext=(oy + D + 1.5,))
        dim_v(ax, oy + USB_Z0, oy + USB_Z1, ox + W + 4.0, '3.4', size=4.8, ext=(ox + W - 0.5,))
        dim_v(ax, oy, oy + USB_Z0, ox + W + 9.0, '1.6', size=4.8, ext=(ox + W - 0.5,))
