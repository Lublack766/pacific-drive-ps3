#!/usr/bin/env python3
# Genera: data/font.bin (atlas RGBA crudo), source/font_metrics.h,
# ICON0.PNG (320x176), pkgfiles/PIC1.PNG (1920x1080) y arte conceptual.
# Todo es original (dibujado por codigo).
import math, random, struct, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

# ---------------------------------------------------------------- fuente
CELL_W, CELL_H, COLS, ROWS = 48, 64, 16, 6      # 96 caracteres (32..127)
ATLAS_W, ATLAS_H = CELL_W * COLS, CELL_H * ROWS  # 768 x 384
font = ImageFont.truetype(FONT, 44)
atlas = Image.new("RGBA", (ATLAS_W, ATLAS_H), (255, 255, 255, 0))
advances = []
for i in range(96):
    ch = chr(32 + i) if i < 95 else " "
    cx, cy = (i % COLS) * CELL_W, (i // COLS) * CELL_H
    layer = Image.new("L", (CELL_W, CELL_H), 0)
    d = ImageDraw.Draw(layer)
    d.text((4, 6), ch, font=font, fill=255)
    atlas.paste(Image.new("RGBA", (CELL_W, CELL_H), (255, 255, 255, 255)), (cx, cy), layer)
    adv = font.getlength(ch)
    advances.append(min(adv, CELL_W - 6))
raw = bytearray()
for (r, g, b, a) in atlas.get_flattened_data() if hasattr(atlas,'get_flattened_data') else atlas.getdata():
    raw += bytes((a, r, g, b))                   # A8R8G8B8 en orden big-endian
open(os.path.join(ROOT, "data", "font.bin"), "wb").write(raw)
with open(os.path.join(ROOT, "source", "font_metrics.h"), "w") as f:
    f.write("/* generado por tools/gen_assets.py */\n#ifndef FONT_METRICS_H\n#define FONT_METRICS_H\n")
    f.write("#define FONT_ATLAS_W %d\n#define FONT_ATLAS_H %d\n#define FONT_CELL_W %d\n#define FONT_CELL_H %d\n#define FONT_COLS %d\n"
            % (ATLAS_W, ATLAS_H, CELL_W, CELL_H, COLS))
    f.write("static const float font_adv[96] = {" + ",".join("%.1f" % a for a in advances) + "};\n#endif\n")

# ---------------------------------------------------------------- arte
def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

def scene(w, h, sky_top, sky_bot, glow, car_col, seed, anomaly):
    rnd = random.Random(seed)
    im = Image.new("RGB", (w, h))
    px = ImageDraw.Draw(im)
    hor = int(h * 0.58)
    for y in range(hor):
        px.line([(0, y), (w, y)], fill=lerp(sky_top, sky_bot, y / hor))
    # estrellas
    for _ in range(int(w * h / 4000)):
        x, y = rnd.randrange(w), rnd.randrange(int(hor * 0.8))
        v = rnd.randint(140, 255)
        px.point((x, y), fill=(v, v, v))
    # luna / sol
    gl = Image.new("RGB", (w, h), (0, 0, 0))
    gd = ImageDraw.Draw(gl)
    sx, sy = int(w * 0.72), int(hor * 0.55)
    for r in range(int(h * 0.28), 0, -6):
        c = lerp((0, 0, 0), glow, (1 - r / (h * 0.28)) ** 2)
        gd.ellipse([sx - r, sy - r, sx + r, sy + r], fill=c)
    im = Image.blend(im, Image.eval(Image.composite(gl, im, Image.new("L", (w, h), 255)), lambda v: v), 0.0)
    from PIL import ImageChops
    im = ImageChops.add(im, gl)
    px = ImageDraw.Draw(im)
    # montanas
    for layer, (base, col) in enumerate([(0.50, (20, 28, 40)), (0.56, (12, 18, 28))]):
        pts = [(0, hor)]
        for x in range(0, w + 20, 20):
            pts.append((x, int(h * base + math.sin(x * 0.006 + layer * 2 + seed) * h * 0.05
                                + math.sin(x * 0.021 + seed) * h * 0.02)))
        pts.append((w, hor))
        px.polygon(pts, fill=col)
    # suelo
    for y in range(hor, h):
        t = (y - hor) / (h - hor)
        px.line([(0, y), (w, y)], fill=lerp((14, 22, 20), (6, 9, 10), t))
    # carretera con perspectiva
    vx = w * 0.42
    px.polygon([(vx - 6, hor), (vx + 6, hor), (w * 0.95, h), (w * 0.05, h)], fill=(38, 40, 46))
    for k in range(12):
        t0, t1 = k / 12, (k + 0.5) / 12
        y0, y1 = hor + (h - hor) * t0 ** 1.8, hor + (h - hor) * t1 ** 1.8
        w0, w1 = 1 + 9 * t0 ** 1.8, 1 + 9 * t1 ** 1.8
        px.polygon([(vx - w0, y0), (vx + w0, y0), (vx + w1, y1), (vx - w1, y1)], fill=(200, 190, 120))
    # arboles (conos)
    for _ in range(26):
        side = rnd.choice([-1, 1])
        t = rnd.random() ** 1.5
        y = hor + (h - hor) * t
        x = vx + side * (w * (0.06 + 0.5 * t) + rnd.randint(0, 40))
        s = 8 + 90 * t
        px.polygon([(x, y - s * 2.2), (x - s * 0.6, y), (x + s * 0.6, y)], fill=(8, 28 + int(30 * t), 22))
    # anomalia
    if anomaly == "orbs":
        for _ in range(7):
            ox, oy, r = rnd.randint(int(w * .1), int(w * .9)), rnd.randint(int(h * .45), int(h * .75)), rnd.randint(8, 22)
            for k in range(6, 0, -1):
                c = lerp((0, 0, 0), (60, 255, 220), (1 - k / 6) ** 1.5)
                px.ellipse([ox - r * k / 2, oy - r * k / 2, ox + r * k / 2, oy + r * k / 2], fill=c)
    if anomaly == "storm":
        x, y = int(w * 0.6), 0
        for _ in range(14):
            nx, ny = x + rnd.randint(-40, 40), y + h * 0.05
            px.line([(x, y), (nx, ny)], fill=(230, 220, 255), width=5)
            x, y = nx, ny
    # coche original (silueta angular, vista trasera 3/4)
    cx, cy = w * 0.40, h * 0.82
    cw = w * 0.30
    px.polygon([(cx - cw / 2, cy), (cx + cw / 2, cy), (cx + cw * 0.46, cy - cw * 0.24),
                (cx + cw * 0.30, cy - cw * 0.42), (cx - cw * 0.30, cy - cw * 0.42),
                (cx - cw * 0.46, cy - cw * 0.24)], fill=car_col)
    px.polygon([(cx - cw * 0.26, cy - cw * 0.38), (cx + cw * 0.26, cy - cw * 0.38),
                (cx + cw * 0.34, cy - cw * 0.24), (cx - cw * 0.34, cy - cw * 0.24)], fill=(18, 26, 34))
    for sgn in (-1, 1):
        px.ellipse([cx + sgn * cw * 0.40 - 14, cy - cw * 0.14 - 8, cx + sgn * cw * 0.40 + 14, cy - cw * 0.14 + 8], fill=(255, 60, 50))
        px.rectangle([cx + sgn * cw * 0.50 - 20, cy - 4, cx + sgn * cw * 0.50 + 20, cy + cw * 0.12], fill=(10, 10, 12))
    return im.filter(ImageFilter.GaussianBlur(0.6))

def title(im, big=True):
    d = ImageDraw.Draw(im)
    w, h = im.size
    f1 = ImageFont.truetype(FONT, int(h * 0.11))
    f2 = ImageFont.truetype(FONT, int(h * 0.045))
    t1, t2 = "P.A.C.I.F.I.C", "D.R.I.V.E"
    for off, col in ((4, (0, 0, 0)), (0, (255, 244, 214))):
        d.text((w * 0.05 + off, h * 0.06 + off), t1, font=f1, fill=col)
    d.text((w * 0.05 + 4, h * 0.19 + 4), t2, font=f1, fill=(0, 0, 0))
    d.text((w * 0.05, h * 0.19), t2, font=f1, fill=(120, 255, 225))
    d.text((w * 0.05, h * 0.33), "Desarrollado por Lublack766", font=f2, fill=(210, 210, 215))

concepts = [
    ("concepto_1_noche_orbes", (4, 8, 26), (20, 40, 70), (50, 90, 160), (190, 90, 40), 11, "orbs"),
    ("concepto_2_tormenta", (22, 8, 34), (70, 28, 80), (160, 60, 190), (60, 130, 150), 23, "storm"),
    ("concepto_3_amanecer", (30, 30, 60), (230, 120, 80), (255, 170, 90), (210, 200, 70), 37, None),
]
for name, top, bot, glow, car, seed, an in concepts:
    im = scene(1280, 720, top, bot, glow, car, seed, an)
    title(im)
    im.save(os.path.join(ROOT, "arte_conceptual", name + ".png"))

# Icono (el concepto 2 es el elegido): recorte 320x176 con texto corto
sel = scene(1280, 704, *concepts[1][1:6], concepts[1][6])
icon = sel.resize((320, 176), Image.LANCZOS)
d = ImageDraw.Draw(icon)
f = ImageFont.truetype(FONT, 27)
for off, col in ((2, (0, 0, 0)), (0, (255, 244, 214))):
    d.text((8 + off, 6 + off), "P.A.C.I.F.I.C", font=f, fill=col)
for off, col in ((2, (0, 0, 0)), (0, (120, 255, 225))):
    d.text((8 + off, 34 + off), "D.R.I.V.E", font=ImageFont.truetype(FONT, 20), fill=col)
icon.save(os.path.join(ROOT, "ICON0.PNG"))

# Fondo del XMB (PIC1 1920x1080)
pic = scene(1920, 1080, *concepts[1][1:6], concepts[1][6])
pic.save(os.path.join(ROOT, "pkgfiles", "PIC1.PNG"))
print("assets listos")
