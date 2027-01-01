"""Crop the VM pictures of smart selection for the home page of the website.

Use:   python scripts/crop_website_pictures.py [name] [top] [bottom] [width] [phone width]
       Without arguments, the script cuts lime-heart at 160 400 1184 779.
       Select a phone width that ends in the gap after a candidate.
Input: txt/website-source/<name>-{light,dark}.png (taken at 200%, both with the same size)
Output: docs/website/assets/<name>-{light,dark}.png        text and the full candidate list
        docs/website/assets/<name>-{light,dark}-phone.png  text and the first candidates

The script only cuts. It does not change the size or the content of the pixels.
It prints the background color, because site.css uses the same color around the picture.
"""
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ARGUMENTS = sys.argv[1:] or ["lime-heart", "160", "400", "1184", "779"]
if len(ARGUMENTS) != 5:
    raise SystemExit("Give all five values: name, top, bottom, width, phone width.")
NAME = ARGUMENTS[0]
TOP, BOTTOM, WIDE, PHONE = map(int, ARGUMENTS[1:])

sources = {theme: Image.open(ROOT / f"txt/website-source/{NAME}-{theme}.png").convert("RGB")
           for theme in ("light", "dark")}
width, height = sources["light"].size
if sources["dark"].size != (width, height):
    raise SystemExit("The light and the dark picture have different sizes.")
if not (0 <= TOP < BOTTOM <= height and 0 < PHONE <= WIDE <= width):
    raise SystemExit(f"The crop values are outside the picture: {width} x {height}.")

for theme, source in sources.items():
    for suffix, right in {"": WIDE, "-phone": PHONE}.items():
        part = source.crop((0, TOP, right, BOTTOM))
        path = ROOT / f"docs/website/assets/{NAME}-{theme}{suffix}.png"
        part.save(path, optimize=True)
        edge = {part.getpixel((x, y)) for x in range(right) for y in (0, part.height - 1)}
        print(path.name, part.size, "background", ["#%02x%02x%02x" % color for color in sorted(edge)])
