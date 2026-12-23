#!/usr/bin/env python3
"""Icono propio de BigRunRecomp: letras «BR» sobre atardecer desértico.

Sin coche, sin bandera y sin arte del juego (decisión de Ivan 2026-12-22).
Genera assets/icon/*, mipmaps/adaptive de Android y la copia de muestra
~/workspace/BigRun-icono.png. Requiere Pillow y la fuente Lato Bold que
ya trae recomp-ui.
"""
import math
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = os.path.join(ROOT, "recomp-ui/assets/common/fonts/LatoLatin-Bold.ttf")
S = 1024  # lienzo maestro; todo se reduce desde aquí


def gradient(size):
    """Atardecer suave: índigo arriba -> naranja -> arena abajo."""
    top, mid, bot = (43, 32, 84), (214, 96, 48), (240, 178, 92)
    img = Image.new("RGB", (size, size))
    px = img.load()
    for y in range(size):
        t = y / (size - 1)
        if t < 0.55:
            k = t / 0.55
            c = tuple(int(top[i] + (mid[i] - top[i]) * k) for i in range(3))
        else:
            k = (t - 0.55) / 0.45
            c = tuple(int(mid[i] + (bot[i] - mid[i]) * k) for i in range(3))
        for x in range(size):
            px[x, y] = c
    return img


def dunes(draw, size, color, base, amp, phase):
    pts = [(0, size)]
    for x in range(0, size + 1, 8):
        y = base + amp * math.sin(phase + x / size * math.pi * 1.6)
        pts.append((x, y))
    pts.append((size, size))
    draw.polygon(pts, fill=color)


def letters(size, fill=(255, 250, 240), shadow=(30, 18, 40)):
    """«BR» grande, recto y centrado exacto, en capa transparente.

    Sin inclinación ni cizalla (decisión de Ivan 2026-12-22: letras más
    centradas y rectas, no tan dobladas).
    """
    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    font = ImageFont.truetype(FONT, int(size * 0.52))
    text = "BR"
    # Centrado por el bbox real del texto (con stroke), sin desplazamientos.
    stroke = max(2, size // 128)
    box = d.textbbox((0, 0), text, font=font, stroke_width=stroke)
    w, h = box[2] - box[0], box[3] - box[1]
    x = (size - w) / 2 - box[0]
    y = (size - h) / 2 - box[1]
    d.text((x + size * 0.012, y + size * 0.016), text, font=font,
           fill=shadow + (200,), stroke_width=stroke,
           stroke_fill=shadow + (200,))
    d.text((x, y), text, font=font, fill=fill + (255,),
           stroke_width=stroke, stroke_fill=shadow + (255,))
    return layer


def master():
    img = gradient(S)
    d = ImageDraw.Draw(img, "RGBA")
    # Sol bajo, tras las letras.
    r = int(S * 0.21)
    cx, cy = S // 2, int(S * 0.60)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 205, 110, 235))
    dunes(d, S, (146, 74, 52, 255), S * 0.82, S * 0.035, 0.6)
    dunes(d, S, (92, 44, 44, 255), S * 0.90, S * 0.03, 2.4)
    img = img.convert("RGBA")
    img.alpha_composite(letters(S))
    return img


def save(img, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)
    print(" ", os.path.relpath(path, ROOT), img.size)


def main():
    m = master()
    for n in (1024, 512, 256):
        save(m.resize((n, n), Image.LANCZOS),
             os.path.join(ROOT, f"assets/icon/bigrun-icon-{n}.png"))
    ico = os.path.join(ROOT, "assets/icon/bigrun.ico")
    m.save(ico, sizes=[(16, 16), (24, 24), (32, 32), (48, 48),
                       (64, 64), (128, 128), (256, 256)])
    print(" ", os.path.relpath(ico, ROOT))

    # Android: mipmaps clásicos (cuadrado y redondo) + adaptive icon.
    res = os.path.join(ROOT, "android/app/src/main/res")
    for name, n in [("mdpi", 48), ("hdpi", 72), ("xhdpi", 96),
                    ("xxhdpi", 144), ("xxxhdpi", 192)]:
        save(m.resize((n, n), Image.LANCZOS),
             os.path.join(res, f"mipmap-{name}/ic_launcher.png"))
        round_img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
        mask = Image.new("L", (n * 4, n * 4), 0)
        ImageDraw.Draw(mask).ellipse([0, 0, n * 4, n * 4], fill=255)
        round_img.paste(m.resize((n, n), Image.LANCZOS), (0, 0),
                        mask.resize((n, n), Image.LANCZOS))
        save(round_img, os.path.join(res, f"mipmap-{name}/ic_launcher_round.png"))
    # Adaptive: fondo = atardecer+dunas, frente = letras en zona segura.
    bg = gradient(432)
    d = ImageDraw.Draw(bg, "RGBA")
    r = int(432 * 0.21)
    d.ellipse([216 - r, int(432 * 0.60) - r, 216 + r, int(432 * 0.60) + r],
              fill=(255, 205, 110, 235))
    dunes(d, 432, (146, 74, 52, 255), 432 * 0.82, 432 * 0.035, 0.6)
    dunes(d, 432, (92, 44, 44, 255), 432 * 0.90, 432 * 0.03, 2.4)
    save(bg.convert("RGBA"), os.path.join(res, "drawable/ic_launcher_background.png"))
    fg = Image.new("RGBA", (432, 432), (0, 0, 0, 0))
    fg.alpha_composite(letters(432).resize((330, 330), Image.LANCZOS), (51, 51))
    save(fg, os.path.join(res, "drawable/ic_launcher_foreground.png"))

    save(m.resize((512, 512), Image.LANCZOS),
         os.path.expanduser("~/workspace/BigRun-icono.png"))


if __name__ == "__main__":
    main()
