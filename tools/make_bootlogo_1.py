#!/usr/bin/env python3
"""Create both mono3DS RGDS boot screens with Noto Sans JP Bold."""
from pathlib import Path
import struct

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FONT_PATH = ROOT / 'fonts/NotoSansJP-Bold.ttf'
SIZE = (640, 480)


def save_bmp(image: Image.Image, path: Path) -> None:
    image = image.convert('RGB')
    width, height = image.size
    stride = (width * 3 + 3) & ~3
    rgb = image.tobytes()
    pixels = bytearray()
    # Use bottom-up rows and a positive height. The device boot splash loader
    # does not display top-down BMPs (negative DIB height).
    for y in range(height - 1, -1, -1):
        row = rgb[y * width * 3:(y + 1) * width * 3]
        bgr = bytearray(len(row))
        bgr[0::3], bgr[1::3], bgr[2::3] = row[2::3], row[1::3], row[0::3]
        pixels.extend(bgr)
        pixels.extend(b'\0' * (stride - len(bgr)))
    offset = 54
    header = struct.pack('<2sIHHI', b'BM', offset + len(pixels), 0, 0, offset)
    dib = struct.pack('<IiiHHIIiiII', 40, width, height, 1, 24, 0,
                      len(pixels), 2834, 2834, 0, 0)
    path.write_bytes(header + dib + pixels)


def main() -> None:
    preview = ROOT / 'tools/previews'
    preview.mkdir(parents=True, exist_ok=True)
    logo = Image.new('RGB', SIZE, (0, 0, 0))
    logo_draw = ImageDraw.Draw(logo)
    logo_draw.text((15, 20), 'mono3DS RGDS',
                   font=ImageFont.truetype(str(FONT_PATH), 20), fill=(187, 187, 187))
    logo_draw.text((15, 47), 'NINTENDO 3DS',
                   font=ImageFont.truetype(str(FONT_PATH), 26), fill=(255, 255, 255))
    save_bmp(logo, ROOT / 'skeleton/bootlogo-0.bmp')
    logo.save(preview / 'bootlogo-0.png')
    image = Image.new('RGB', SIZE, (38, 38, 38))
    draw = ImageDraw.Draw(image)

    def draw_shadowed(position, text, font, color):
        x, y = position
        draw.text((x + 2, y + 2), text, font=font, fill=(0, 0, 0))
        draw.text(position, text, font=font, fill=color)
    brand = ImageFont.truetype(str(FONT_PATH), 19)
    title = ImageFont.truetype(str(FONT_PATH), 26)
    label_font = ImageFont.truetype(str(FONT_PATH), 16)
    action_font = ImageFont.truetype(str(FONT_PATH), 24)

    draw_shadowed((12, 11), 'mono3DS RGDS', brand, (187, 187, 187))
    draw_shadowed((12, 36), 'CONTROLS', title, (255, 255, 255))
    controls = [
        ('GAME MENU', 'MENU', 28, 129),
        ('SYSTEM MENU', 'MENU AGAIN', 338, 129),
        ('SCREENSHOT', 'MENU + A', 28, 235),
        ('FAST-FORWARD', 'HOLD BACK', 338, 235),
        ('BRIGHTNESS', 'MENU + R1 / L1', 28, 341),
    ]
    for label, action, x, y in controls:
        draw_shadowed((x, y), label, label_font, (187, 187, 187))
        draw_shadowed((x, y + 21), action, action_font, (255, 255, 255))

    save_bmp(image, ROOT / 'skeleton/bootlogo-1.bmp')
    image.save(preview / 'bootlogo-1.png')


if __name__ == '__main__':
    main()
