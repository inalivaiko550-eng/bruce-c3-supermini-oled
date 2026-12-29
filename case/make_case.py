# -*- coding: utf-8 -*-
"""Generate printable A4 sheets (PNG 300 dpi + vector PDF) for the Bruce C3 case."""
import os, sys, textwrap
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from case_geom import *
from case_layout import draw_internal

OUT = os.path.dirname(os.path.abspath(__file__))


def para(ax, x, y, w_mm, s, size=5.4, color=INK, weight='normal', dy=2.45, z=9):
    """Multiline paragraph wrapped roughly to width w_mm; returns next y."""
    cpl = max(10, int(w_mm / (size * 0.3528 * 0.55)))
    lines = []
    for raw in s.split('\n'):
        lines.extend(textwrap.wrap(raw, cpl) or [''])
    T(ax, x, y, '\n'.join(lines), size=size, color=color, weight=weight,
      ha='left', va='top', z=z, lsp=1.28)
    return y + len(lines) * dy


def save(fig, name):
    pdf = os.path.join(OUT, name + '.pdf')
    png = os.path.join(OUT, name + '.png')
    fig.savefig(pdf, format='pdf')
    fig.savefig(png, dpi=300)
    plt.close(fig)
    print('saved', pdf, png)


def make_sheet1():
    fig, ax = new_page()
    page_header(
        ax,
        'BRUCE C3 · ШАБЛОНЫ КОРПУСА 1:1 (обводка 3D-ручкой)',
        'Габарит 46 × 90 × 15 мм (Ш × В × Т) · сплошные контуры — обводить · пунктир и серый текст — ориентиры',
        1)
    oy1 = 25.0
    T(ax, 10, 20.6, '1 · ЛИЦЕВАЯ ПАНЕЛЬ (лицо)', size=6.5, weight='bold')
    T(ax, 60, 20.6, '2 · ЗАДНЯЯ КРЫШКА (вид сзади)', size=6.5, weight='bold')
    T(ax, 110, 20.6, '3 · ВНУТРЕННЯЯ КОМПОНОВКА', size=6.5, weight='bold')
    T(ax, 173.5, 20.6, '4 · вид справа', size=5.6, weight='bold', ha='center')
    T(ax, 191.5, 20.6, '5 · вид слева', size=5.6, weight='bold', ha='center')

    draw_front_panel(ax, 10, oy1)
    draw_back_panel(ax, 60, oy1)
    draw_internal(ax, 110, oy1)
    draw_side_view(ax, 166, oy1, 'right')
    draw_side_view(ax, 184, oy1, 'left')

    # ---- row 2 ----
    oy2 = 129.0
    T(ax, 10, 124.6, '8 · ЗАПАСНОЙ КОНТУР (2 шт.)', size=6.2, weight='bold')
    T(ax, 60, 124.6, '8 · ЗАПАСНОЙ КОНТУР', size=6.2, weight='bold')
    for x0 in (10, 60):
        draw_outer(ax, x0, oy2, lw=1.9)
        T(ax, x0 + 23, oy2 + 45, '46 × 90 мм\nзапасной контур', size=4.6, color=LGRAY,
          ha='center', va='center', z=8)

    # top & bottom views in column 3
    T(ax, 110, 124.6, '6 · ВИД СВЕРХУ', size=6.2, weight='bold')
    draw_top_view(ax, 110, 130.0)
    T(ax, 110, 153.0, '7 · ВИД СНИЗУ (два окна USB-C)', size=6.2, weight='bold')
    draw_bottom_view(ax, 110, 160.0)
    yb = 178.0
    yb = para(ax, 110, yb, 46.0,
              'Гнёзда USB-C: оба окна 10 × 3.4 мм, отступ от лица 1.6 мм.\n'
              'Центры: ESP32-C3 — X=14.0; TP4056 — X=33.5.',
              size=4.6, color=GRAY, dy=2.5)
    yb += 1.0
    T(ax, 110, yb, 'ПОДСКАЗКИ ПО СБОРКЕ', size=5.6, weight='bold', color=INK)
    yb = para(ax, 110, yb + 3.0, 46.0,
              '• OLED: VCC→3V3, GND→GND, SDA→GPIO8, SCL→GPIO9 (пины смотри на модуле).\n'
              '• Кнопки: PREV→GPIO0, SEL→GPIO2, NEXT→GPIO1; второй контакт — GND.\n'
              '• Аккум → TP4056 (B+/B−); USB-C плат смотрят вниз, в окна.\n'
              '• TP4056 OUT+ = 3.0–4.2 В: не в 3V3 ESP! Нужен boost 5 В в пин 5V.',
              size=4.7, color=GRAY, dy=2.45)

    # right column notes
    y = 124.6
    T(ax, 163, y, 'КАК ПОЛЬЗОВАТЬСЯ', size=6.4, weight='bold')
    y = para(ax, 163, y + 3.3, 37.0,
             '• Печать: A4, масштаб 100% / «Реальный размер». Выключи «по размеру страницы».\n'
             '• Внизу — 100-мм линейка: приложи линейку и проверь.\n'
             '• Сплошные контуры — обводить 3D-ручкой. Пунктир, серый текст и цветная заливка — ориентиры, не обводить.\n'
             '• 1 и 2 — две половинки корпуса; внешний контур одинаковый. Проще обвести 1, а 2 использовать как зеркальную схему внутренностей.\n'
             '• 4 и 5 — боковины: толщина 15 мм, высота 90 мм. Красные выступы на виде 4 — колпачки кнопок (~1.5 мм).\n'
             '• 6 — верх (глухой), 7 — низ с двумя окнами USB-C.\n'
             '• 8 — запасные контуры, если рука дрогнула.\n'
             '• Стенки: бок/верх/низ 2.5 мм, лицо и зад 1.5 мм, внутри 12 мм.\n'
             '• Подробности, размеры и подключение — на листе 2.',
             size=5.0, color=GRAY, dy=2.35)

    # bottom summary + ruler
    y = para(ax, 10, 226.0, 112.0,
             'ИТОГОВЫЕ РАЗМЕРЫ: корпус 46 × 90 × 15 мм · окно OLED 26.8 × 19.4 (R1.2) · кнопки 3×Ø4.0 '
             '(X=39.0; Y=9.5 / 18.75 / 28.0) · окна USB-C 2×(10 × 3.4) на X=14.0 и X=33.5 · аккум 40 × 20 × 6 мм '
             '· платы: ESP32-C3 18 × 22.5, TP4056 17 × 26, OLED-модуль 27.5 × 27.5.',
             size=5.8, color=INK, dy=2.8)
    old_ruler = None
    ruler(ax, 10, 279.0, 'КОНТРОЛЬ МАСШТАБА: от 0 до 100 должно быть ровно 100 мм (печать 100%, без «Fit to page»)')
    para(ax, 118, 229.0, 82.0,
         'Лист 2 — сборочный чертёж: внутренняя компоновка 1:1 с подписями пинов, размеры, разрез по толщине и памятка по питанию.\n\n'
         'Если 100-мм отрезок на бумаге не равен 100 мм — перепечатай с масштабом «100%» (Actual size); иначе детали не совпадут.',
         size=5.5, color=GRAY, dy=2.55)

    save(fig, 'Bruce_C3_case_sheet1')


def legend_item(ax, x, y, w, color, title, body, size=5.9, hsize=6.3, dy=2.55):
    T(ax, x, y, title, size=hsize, color=color, weight='bold')
    y2 = para(ax, x + 3.0, y + 3.15, w - 3.0, body, size=size, color=INK, dy=dy)
    return max(y + 3.6, y2) + 1.05


def make_sheet2():
    fig, ax = new_page()
    page_header(
        ax,
        'BRUCE C3 · СБОРОЧНЫЙ ЧЕРТЁЖ И РАЗМЕРЫ',
        'Все виды 1:1 · внутренняя компоновка, размеры, разрез, подключение · A4, печать 100%',
        2)

    # ================= top-left: internal layout =================
    T(ax, 10, 20.6, '1 · ВНУТРЕННЯЯ КОМПОНОВКА 1:1', size=6.5, weight='bold')
    draw_internal(ax, 10, 25.0)
    para(ax, 10, 117.3, 46.0,
         'Лицо снято. Сверху — OLED и кнопки; ниже — аккум; внизу — ESP32-C3 и TP4056 (USB-C вниз).',
         size=4.5, color=GRAY, dy=2.25)

    # ================= top-right: legend =================
    lx, lw = 66.0, 134.0
    T(ax, lx, 20.6, 'СПЕЦИФИКАЦИЯ И ПОДКЛЮЧЕНИЕ', size=7.0, weight='bold')
    y = 25.8
    y = legend_item(ax, lx, y, lw, BLUE,
        '■ 1 · OLED 0.96″ SSD1306, I2C, 128×64 · модуль 27.5×27.5 · окно 26.8×19.4',
        'VCC → 3V3 · GND → GND · SDA → GPIO8 · SCL → GPIO9. Четыре пина на верхнем краю модуля; '
        'их порядок (обычно GND–VCC–SCL–SDA) сверь с надписями на своём модуле. '
        'Родной адрес 0x3C уже прописан в прошивке.')
    y = legend_item(ax, lx, y, lw, RED,
        '■ 2 · Кнопки 6×6×5 мм (3 шт) на лицевой панели, сверху вниз: PREV · SEL · NEXT',
        'PREV → GPIO0 · SEL → GPIO2 · NEXT → GPIO1; второй вывод каждой кнопки → общий GND. '
        'Отверстия Ø4.0, X=39.0, Y=9.5 / 18.75 / 28.0 (шаг 9.25). '
        'Если кнопки 3×6 мм — отверстия можно уменьшить до 2.5–3 мм.')
    y = legend_item(ax, lx, y, lw, GREEN,
        '■ 3 · ESP32-C3 SuperMini 22.5×18 — USB-C вниз, компонентами к себе (лицо)',
        'Левый ряд сверху вниз: GPIO0, 1, 2, 3, 4, 3V3, GND, 5V.  Правый ряд сверху вниз: GPIO21, 20, 10, 9, 8, 7, 6, 5.  '
        'I2C у нас: SDA=GPIO8, SCL=GPIO9; кнопки: GPIO0 / 1 / 2; IR (опция): TX=GPIO3, RX=GPIO4.')
    y = legend_item(ax, lx, y, lw, ORANGE,
        '■ 4 · Аккум LiPo 40×20×6 мм (~500 мА·ч, тип 602040):',
        'Провода → TP4056: «+» к B+, «−» к B−. Место 40×20, толщина до 6–7 мм. '
        'Если твой аккум другого размера — померь и скажи, пересчитаю корпус.')
    y = legend_item(ax, lx, y, lw, PURPLE,
        '■ 5 · TP4056 Type-C с защитой 17×26 (повёрнут вертикально, USB-C вниз):',
        'B+/B− → аккум; OUT+/OUT− → нагрузка. Расположение площадок смотри на своём модуле. '
        'USB-C обоих модулей выходят в два окна в нижней стенке (X=14.0 и X=33.5).')
    # power warning
    y += 0.6
    T(ax, lx, y, '⚠ ПИТАНИЕ — ПРОЧТИ ДО ПАЙКИ', size=6.4, color=RED, weight='bold')
    y = para(ax, lx + 3.0, y + 3.15, lw - 3.0,
             'TP4056 выдаёт на OUT+/OUT− напряжение аккума 3.0–4.2 В. Напрямую в пин 3V3 ESP32 нельзя '
             '(максимум 3.6 В), а в пин 5V мало — штатный стабилизатор может не вытянуть. '
             'Нужен повышающий модуль 5 В (например MT3608: OUT+/OUT− → IN+/IN−, OUT 5 В → пин 5V ESP и GND → GND) '
             'или LDO. Не подавай одновременно 5 В с USB ESP и OUT+ аккума без диодов/развязки. '
             'Аккум подключай только к B+/B− (через защиту TP4056).',
             size=5.6, color=RED, dy=2.4)
    # wires line
    T(ax, lx, y + 0.3, 'Провода: OLED — 4×28–30 AWG; кнопки — на GND; USB-C ESP32 — прошивка и Serial.',
      size=5.2, color=GRAY)

    # ================= middle-left: dimensioned front =================
    fx, fy = 27.0, 137.0
    T(ax, fx + W / 2, 125.0, '2 · ЛИЦЕВАЯ ПАНЕЛЬ — РАЗМЕРЫ 1:1', size=6.4, weight='bold', ha='center')
    draw_front_panel(ax, fx, fy, guides=False, marks=False)
    for lab, yb in zip(('PREV', 'SEL', 'NEXT'), BTN_YS):
        T(ax, fx + 36.7, fy + yb, lab, size=3.6, color=RED, ha='right', va='center', weight='bold')
    # overall dims
    dim_h(ax, fx, fx + W, fy - 6.0, '46', ext=(fy - 0.5,), size=5.4)
    dim_v(ax, fy, fy + H, fx - 11.5, '90', ext=(fx - 0.5,), size=5.4)
    # height chain on the right
    xs = fx + W + 11.0
    ys = [fy + v for v in (0, 5.0, 32.5, 36.0, 56.0, 61.0, 87.0, 90.0)]
    labs = ['5', '27.5', '3.5', '20', '5', '26', '3']
    T(ax, xs, fy - 7.2, 'высоты, мм', size=4.4, color=GRAY, ha='center', va='bottom')
    for a, b, lab in zip(ys[:-1], ys[1:], labs):
        dim_v(ax, a, b, xs, lab, size=4.25, lw=0.45, ext=(fx + W + 0.7,), text_off=-0.75)
    # notes under front view
    para(ax, 10, 231.5, 96.0,
         'Окно OLED: 26.8×19.4, R1.2; левый верх (5.6; 7.1) · модуль OLED 27.5×27.5: (5.25; 5.0) · '
         'кнопки: 3 отв. Ø4.0, X=39.0, Y=9.5 / 18.75 / 28.0 · наружный радиус R6. '
         'Разбивка высот справа: 5 + 27.5 + 3.5 + 20 + 5 + 26 + 3 = 90 мм.',
         size=5.0, color=GRAY, dy=2.25)

    # ================= middle: bottom view & section =================
    # bottom view
    bx, by = 108.0, 138.0
    T(ax, bx, 125.0, '4 · ВИД СНИЗУ + ОКНА USB-C 1:1', size=6.2, weight='bold')
    draw_bottom_view(ax, bx, by, labels=True)
    for cx in (C3['x'] + C3['w'] / 2, TP['x'] + TP['w'] / 2):
        dim_h(ax, bx + cx - USB_SLOT_HALF, bx + cx + USB_SLOT_HALF, by + D + 5.5, '10',
              size=4.4, lw=0.45, ext=(by + USB_Z1,))
    dim_h(ax, bx, bx + 14.0, by + D + 13.0, '14', size=4.6, lw=0.45, ext=(by + D + 1.0,))
    dim_h(ax, bx, bx + 33.5, by + D + 13.0, '33.5', size=4.6, lw=0.45, ext=(by + D + 1.0,))
    dim_v(ax, by + USB_Z0, by + USB_Z1, bx + W + 5.2, '3.4', size=4.4, lw=0.45, ext=(bx + W - 0.4,))
    dim_v(ax, by, by + USB_Z0, bx + W + 10.2, '1.6', size=4.4, lw=0.45, ext=(bx + W - 0.4,))
    T(ax, bx, by + D + 22.0, 'Окна USB-C: 10 × 3.4 мм; отступ от лица 1.6 мм; X=14.0 (ESP32-C3) и X=33.5 (TP4056).',
      size=4.55, color=GRAY)

    # cross-section through battery
    sx, sy = 108.0, 196.0
    T(ax, sx, 183.5, '5 · РАЗРЕЗ ПО ТОЛЩИНЕ (лицо сверху) 1:1', size=6.2, weight='bold')
    rr(ax, sx, sy, W, D, 2.4, fc='#e0e0e0', ec=INK, lw=1.5, z=5)
    rr(ax, sx + WALL, sy + FW, W - 2 * WALL, CAV, 1.8, fc=WHITE, ec=GRAY, lw=0.5,
       ls=(0, (2.2, 1.8)), z=6)
    rr(ax, sx + BAT['x'], sy + FW + (CAV - BAT['th']) / 2, BAT['w'], BAT['th'], 1.4,
       fc=ORANGE_L, ec=ORANGE, lw=1.0, z=7)
    T(ax, sx + W / 2, sy + FW + CAV / 2, 'аккум 40 × 6', size=5.0, color=ORANGE, ha='center',
      va='center', weight='bold', z=9)
    T(ax, sx + W / 2, sy + D + 3.2, 'лицо 1.5  +  внутри 12  +  зад 1.5  =  15 мм', size=4.7,
      color=GRAY, ha='center', va='top')
    # depth chain on the right of section
    sxr = sx + W + 11.0
    zs = [sy + v for v in (0, 1.5, 4.5, 10.5, 13.5, 15.0)]
    for a, b, lab in zip(zs[:-1], zs[1:], ['1.5', '3', '6', '3', '1.5']):
        dim_v(ax, a, b, sxr, lab, size=4.25, lw=0.45, ext=(sx + W + 0.5,), text_off=-0.75)
    T(ax, sxr, sy - 6.5, 'толщина, мм', size=4.3, color=GRAY, ha='center', va='bottom')

    # ================= middle-right: dimensioned right side =================
    rx, ry = 180.0, 140.0
    T(ax, rx + D / 2, 125.0, '3 · ВИД СПРАВА (кнопки)', size=6.2, weight='bold', ha='center')
    draw_side_view(ax, rx, ry, 'right', labels=False)
    # internal wall lines
    line(ax, [(rx + FW, ry + 3.0), (rx + FW, ry + H - 3.0)], color=GRAY, lw=0.45, ls=(0, (2, 1.8)), z=7)
    line(ax, [(rx + D - BW, ry + 3.0), (rx + D - BW, ry + H - 3.0)], color=GRAY, lw=0.45, ls=(0, (2, 1.8)), z=7)
    dim_h(ax, rx, rx + D, ry - 6.0, '15', size=5.0, lw=0.5, ext=(ry - 0.5,))
    dim_v(ax, ry, ry + H, rx + D + 5.4, '90', size=5.2, lw=0.5, ext=(rx + D + 0.5,), text_off=-0.75)
    T(ax, rx + D / 2 - 1.4, ry + 60.0, 'ПЕРЕД', size=4.2, color=GRAY, ha='center', va='center', rot=90)
    T(ax, rx + D + 2.5, ry + 60.0, 'ЗАД', size=4.2, color=GRAY, ha='center', va='center', rot=90)
    para(ax, 165.0, ry + H + 4.0, 35.0,
         'Колпачки кнопок выступают на ~1.5 мм (красные). Толщина 15 мм; пунктир — стенки 1.5 мм.',
         size=4.5, color=GRAY, dy=2.25)

    # ================= bottom notes =================
    T(ax, 10, 250.0, 'ПАМЯТКА ПО СБОРКЕ И ПЕЧАТИ', size=6.6, weight='bold')
    para(ax, 10, 254.5, 94.0,
         '• Печать: A4, 100% / «Реальный размер», без «по размеру страницы». Сверь 100-мм линейку.\n'
         '• Толщина 15 мм рассчитана на провода без гребёнок: OLED, ESP и TP4056 паяй проводом 28–30 AWG напрямую или на низкий штыревой разъём.\n'
         '• Лицо и задняя крышка — две одинаковые по контуру половинки; склей/сплавь по периметру. Стенки: 2.5 мм по бокам/сверху/снизу.',
         size=5.2, color=GRAY, dy=2.45)
    para(ax, 110, 254.5, 90.0,
         '• Сначала проверь по бумажному шаблону реальные размеры своего OLED-модуля, аккума и кнопок — модули бывают 27.3×27.8 и 29.2×27.2 мм.\n'
         '• Подгони окно OLED под стекло: если оно меньше/больше — скажи размеры, пересчитаю за 5 минут.\n'
         '• Готовые файлы: D:\\bruce_c3\\case (PDF и PNG 300 dpi).',
         size=5.2, color=GRAY, dy=2.45)

    ruler(ax, 10, 282.0, 'КОНТРОЛЬ МАСШТАБА: от 0 до 100 должно быть ровно 100 мм (печать 100%, без «Fit to page»)')
    save(fig, 'Bruce_C3_case_sheet2')


if __name__ == '__main__':
    which = sys.argv[1] if len(sys.argv) > 1 else 'all'
    if which in ('1', 'all'):
        make_sheet1()
    if which in ('2', 'all'):
        make_sheet2()
