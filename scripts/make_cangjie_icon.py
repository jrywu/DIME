"""Make src/image/TSFCangjie.ico, the icon of the input method 倉頡.

The style follows the other TSF icons: one black character on a white square with a gray border.
Use: python scripts/make_cangjie_icon.py
Needs: Pillow, and the Windows font Microsoft JhengHei.
"""
import os
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SIZES = (16, 20, 24, 32, 40, 48)
FONT = Path(os.environ["WINDIR"]) / "Fonts" / "msjh.ttc"
OUTPUT = Path(__file__).resolve().parent.parent / "src" / "image" / "TSFCangjie.ico"


def draw(size: int) -> Image.Image:
    image = Image.new("RGBA", (size, size), "white")
    pen = ImageDraw.Draw(image)
    font = ImageFont.truetype(str(FONT), round(size * 0.96))
    # Put the center of the visible strokes in the center of the square.
    left, top, right, bottom = pen.textbbox((0, 0), "倉", font=font)
    pen.text(((size - left - right) / 2, (size - top - bottom) / 2), "倉", font=font, fill="black")
    pen.rectangle((0, 0, size - 1, size - 1), outline=(128, 128, 128, 255))
    return image


def main() -> None:
    images = [draw(size) for size in SIZES]
    images[-1].save(OUTPUT, sizes=[(s, s) for s in SIZES], append_images=images[:-1], bitmap_format="bmp")
    print(OUTPUT)


if __name__ == "__main__":
    main()
