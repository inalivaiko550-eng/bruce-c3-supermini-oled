from PIL import Image, ImageOps, ImageDraw, ImageFont, ImageFilter
import os, sys

SRC = r"D:\ellen_voice\console\ellen_ui\assets\icons\ellen.png"
OUT_DIR = r"D:\bruce_c3\ellen_boot"
os.makedirs(OUT_DIR, exist_ok=True)

W, H = 128, 64
FRAMES = 12
FRAME_MS = 110

def load_font(size, bold=True):
    candidates = [
        r"C:\Windows\Fonts\consolab.ttf" if bold else r"C:\Windows\Fonts\consola.ttf",
        r"C:\Windows\Fonts\arialbd.ttf" if bold else r"C:\Windows\Fonts\arial.ttf",
        r"C:\Windows\Fonts\segoeuib.ttf" if bold else r"C:\Windows\Fonts\segoeui.ttf",
    ]
    for c in candidates:
        if os.path.exists(c):
            try:
                return ImageFont.truetype(c, size)
            except Exception:
                pass
    return ImageFont.load_default()

font_big = load_font(19, True)
font_small = load_font(8, True)

# Prepare portrait: crop alpha/content, grayscale, autocontrast, resize to 54x54
src = Image.open(SRC).convert("RGBA")
# composite on black
bg = Image.new("RGBA", src.size, (0, 0, 0, 255))
bg.alpha_composite(src)
portrait = bg.convert("L")
# crop the rounded icon border a little and square it
w, h = portrait.size
side = min(w, h)
left = (w - side) // 2
top = (h - side) // 2
portrait = portrait.crop((left + 3, top + 3, left + side - 3, top + side - 3))
portrait = ImageOps.autocontrast(portrait)
portrait = portrait.resize((54, 54), Image.Resampling.LANCZOS)

def make_portrait(mode):
    if mode == "dither":
        return portrait.convert("1", dither=Image.Dither.FLOYDSTEINBERG)
    # threshold at a tuned level
    return portrait.point(lambda p: 255 if p > 105 else 0).convert("1")

def render_frames(mode):
    p = make_portrait(mode)
    frames = []
    for f in range(FRAMES):
        im = Image.new("1", (W, H), 0)
        d = ImageDraw.Draw(im)
        # frame border
        d.rectangle([0, 0, W - 1, H - 1], outline=1)
        # portrait with 1px bob
        bob = [0, 0, 0, 1, 1, 1, 0, 0, 0, -1, -1, -1][f % 12]
        px, py = 4, 5 + bob
        im.paste(p, (px, py))
        # portrait frame
        d.rectangle([px - 1, 4, px + 54, 59], outline=1)
        # scanline sweeping across portrait (clipped)
        scan_y = 6 + (f * 4) % 50
        for x in range(px, px + 54):
            # only draw if original pixel is black to keep face visible; bright line effect
            if im.getpixel((x, scan_y)) == 0:
                im.putpixel((x, scan_y), 1)
        # right panel
        tx = 65
        # title
        d.text((tx, 5), "ELLEN", font=font_big, fill=1)
        # divider
        d.line([tx, 28, W - 5, 28], fill=1)
        # status line with animated dots
        dots = "." * (1 + (f % 3))
        d.text((tx, 31), "BOOT" + dots, font=font_small, fill=1)
        # little heart / pulse icon
        hx, hy = tx, 42
        pulse = [1, 1, 2, 1, 1, 1, 2, 1, 1, 1, 2, 1][f % 12]
        # tiny heart (5x5)
        heart = [
            "01010",
            "11111",
            "11111",
            "01110",
            "00100",
        ]
        for yy, row in enumerate(heart):
            for xx, ch in enumerate(row):
                if ch == "1":
                    # pulse thickens every few frames
                    if pulse == 2 and yy == 1:
                        continue
                    im.putpixel((hx + xx, hy + yy), 1)
        # loading bar
        bx, by, bw, bh = tx + 9, 43, 45, 6
        d.rectangle([bx, by, bx + bw, by + bh], outline=1)
        fillw = int((bw - 3) * (f + 1) / FRAMES)
        if fillw > 0:
            d.rectangle([bx + 2, by + 2, bx + 1 + fillw, by + bh - 2], fill=1)
        # bottom text
        d.text((tx, 53), "BRUCE C3", font=font_small, fill=1)
        frames.append(im)
    return frames

def to_palette_frame(fr):
    # Build a P-mode frame with indices 0 (black) / 1 (white) and a 2-color
    # palette.  NOTE: fr.convert("P") keeps the 0/255 "1"-mode values as palette
    # indices, so with a black/white palette index 255 resolves to black and the
    # whole GIF comes out blank.  Map the pixels explicitly to 0/1 instead.
    l = fr.convert("L").point(lambda p: 1 if p > 127 else 0)
    pf = Image.frombytes("P", fr.size, l.tobytes())
    pf.putpalette([0, 0, 0, 255, 255, 255] + [0, 0, 0] * 254)
    return pf

def save(frames, gif_path, sheet_path):
    # Convert to P mode with 2-color palette, preserve 1-bit
    pal_frames = [to_palette_frame(fr) for fr in frames]
    pal_frames[0].save(
        gif_path,
        save_all=True,
        append_images=pal_frames[1:],
        duration=FRAME_MS,
        loop=0,
        optimize=False,
        disposal=2,
    )
    # contact sheet 4x3 scaled 2x
    cols, rows = 4, 3
    sheet = Image.new("L", (W * cols, H * rows), 40)
    for i, fr in enumerate(frames):
        sheet.paste(fr.convert("L"), ((i % cols) * W, (i // cols) * H))
    sheet = sheet.resize((sheet.width * 2, sheet.height * 2), Image.Resampling.NEAREST)
    sheet.save(sheet_path)

for mode in ("dither", "threshold"):
    frames = render_frames(mode)
    save(frames, os.path.join(OUT_DIR, f"ellen_boot_{mode}.gif"), os.path.join(OUT_DIR, f"sheet_{mode}.png"))
    print(mode, "gif bytes", os.path.getsize(os.path.join(OUT_DIR, f"ellen_boot_{mode}.gif")))

# Final chosen animation (threshold: crisp on a 1-bit SSD1306)
import shutil
final_gif = os.path.join(OUT_DIR, "ellen_boot.gif")
shutil.copyfile(os.path.join(OUT_DIR, "ellen_boot_threshold.gif"), final_gif)
data = open(final_gif, "rb").read()
hdr_path = r"D:\bruce_c3\firmware\src\core\ellen_boot_gif.h"
with open(hdr_path, "w", encoding="utf-8", newline="\n") as f:
    f.write("#ifndef __ELLEN_BOOT_GIF_H__\n#define __ELLEN_BOOT_GIF_H__\n\n")
    f.write("// Embedded 128x64 monochrome Ellen boot animation (GIF89a, 12 frames).\n")
    f.write("// Played straight from flash via showGif(data, size) in main.cpp (no filesystem copy).\n")
    f.write("// Regenerate with tools/make_ellen_boot.py.\n")
    f.write("#include <stdint.h>\n#include <stddef.h>\n\n")
    f.write("static const uint8_t ELLEN_BOOT_GIF[] = {\n")
    for i in range(0, len(data), 16):
        chunk = data[i:i+16]
        f.write("    " + ", ".join(f"0x{b:02X}" for b in chunk) + ",\n")
    f.write("};\n")
    f.write(f"static const size_t ELLEN_BOOT_GIF_LEN = {len(data)};\n\n#endif\n")
print("wrote", hdr_path, "bytes", len(data))

