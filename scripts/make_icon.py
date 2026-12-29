#!/usr/bin/env python3
"""Genera el icono de la aplicacion (PNG 256x256 y .ico multi-tamano).

Uso: python scripts/make_icon.py
Requiere Pillow. El resultado se guarda en resources/icons/.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "resources" / "icons"
OUT.mkdir(parents=True, exist_ok=True)

S = 1024  # se dibuja a 4x y se reduce para suavizar


def find_font(candidates, size):
    for path in candidates:
        try:
            return ImageFont.truetype(path, size)
        except OSError:
            continue
    return ImageFont.load_default()


JP_FONTS = [
    r"C:\Windows\Fonts\YuGothB.ttc",
    r"C:\Windows\Fonts\meiryob.ttc",
    r"C:\Windows\Fonts\msgothic.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc",
    "/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc",
    "/usr/share/fonts/truetype/noto/NotoSansCJK-Bold.ttc",
    "/System/Library/Fonts/ヒラギノ角ゴシック W6.ttc",
]
LATIN_FONTS = [
    r"C:\Windows\Fonts\segoeuib.ttf",
    r"C:\Windows\Fonts\arialbd.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
    "/System/Library/Fonts/Helvetica.ttc",
]


def rounded_mask(size, radius):
    mask = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(mask)
    d.rounded_rectangle((0, 0, size - 1, size - 1), radius=radius, fill=255)
    return mask


def build_master():
    # Fondo con degradado diagonal indigo -> azul cielo.
    top = (67, 56, 202)
    bottom = (14, 165, 233)
    grad = Image.new("RGB", (S, S))
    gd = ImageDraw.Draw(grad)
    for y in range(S):
        for_x = y / (S - 1)
        r = int(top[0] + (bottom[0] - top[0]) * for_x)
        g = int(top[1] + (bottom[1] - top[1]) * for_x)
        b = int(top[2] + (bottom[2] - top[2]) * for_x)
        gd.line((0, y, S, y), fill=(r, g, b))
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    img.paste(grad, (0, 0), rounded_mask(S, 220))
    d = ImageDraw.Draw(img)

    # "あ" grande en blanco.
    jp = find_font(JP_FONTS, 600)
    d.text((150, 130), "あ", font=jp, fill=(255, 255, 255, 255))

    # Insignia circular con la "A" (resultado en romaji).
    cx, cy, r = 760, 760, 170
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(255, 255, 255, 255))
    latin = find_font(LATIN_FONTS, 250)
    bbox = d.textbbox((0, 0), "A", font=latin)
    w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
    d.text((cx - w / 2 - bbox[0], cy - h / 2 - bbox[1] - 8), "A", font=latin, fill=(49, 46, 129, 255))

    # Flecha pequena entre ambos.
    d.line((640, 480, 860, 480), fill=(255, 255, 255, 230), width=34)
    d.polygon([(870, 480), (800, 430), (800, 530)], fill=(255, 255, 255, 230))
    return img


def main():
    master = build_master()
    png = master.resize((256, 256), Image.LANCZOS)
    png.save(OUT / "app.png")
    master.resize((512, 512), Image.LANCZOS).save(OUT / "app-512.png")
    sizes = [16, 24, 32, 48, 64, 128, 256]
    master.resize((256, 256), Image.LANCZOS).save(OUT / "app.ico", format="ICO", sizes=[(s, s) for s in sizes])
    print("Iconos generados en", OUT)


if __name__ == "__main__":
    main()
