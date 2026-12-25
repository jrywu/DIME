"""Crop the VM pictures of smart selection for the home page of the website.

Use:   python scripts/crop_website_pictures.py [name] [top] [bottom] [phone width]
       Without arguments, the script cuts smart-selection at 160 400 746.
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
ARGUMENTS = sys.argv[1:] or ["smart-selection", "160", "400", "746"]
if len(ARGUMENTS) != 4:
    raise SystemExit("Give all four values: name, top, bottom, phone width.")
NAME = ARGUMENTS[0]
TOP, BOTTOM, PHONE = map(int, ARGUMENTS[1:])

sources = {theme: Image.open(ROOT / f"txt/website-source/{NAME}-{theme}.png").convert("RGB")
           for theme in ("light", "dark")}
width, height = sources["light"].size
if sources["dark"].size != (width, height):
    raise SystemExit("The light and the dark picture have different sizes.")
if not (0 <= TOP < BOTTOM <= height and 0 < PHONE <= width):
    raise SystemExit(f"The crop values are outside the picture: {width} x {height}.")

for theme, source in sources.items():
    for suffix, right in {"": width, "-phone": PHONE}.items():
        part = source.crop((0, TOP, right, BOTTOM))
        path = ROOT / f"docs/website/assets/{NAME}-{theme}{suffix}.png"
        part.save(path, optimize=True)
        edge = {part.getpixel((x, y)) for x in range(right) for y in (0, part.height - 1)}
        print(path.name, part.size, "background", ["#%02x%02x%02x" % color for color in sorted(edge)])
