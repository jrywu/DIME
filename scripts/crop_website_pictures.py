"""Crop the VM pictures of smart selection for the home page of the website.

Use:   python scripts/crop_website_pictures.py
Input: txt/website-source/smart-selection-{light,dark}.png (1336 x 677 pixels, taken at 200%)
Output: docs/website/assets/smart-selection-{light,dark}.png        text and the full candidate list
        docs/website/assets/smart-selection-{light,dark}-phone.png  text and the first four candidates

The script only cuts. It does not change the size or the content of the pixels.
It prints the background color, because site.css uses the same color around the picture.
"""
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
TOP, BOTTOM = 160, 400
WIDTHS = {"": 1336, "-phone": 746}  # 746 is in the gap after the fourth candidate.

for theme in ("light", "dark"):
    source = Image.open(ROOT / f"txt/website-source/smart-selection-{theme}.png").convert("RGB")
    if source.size != (1336, 677):
        raise SystemExit(f"Unexpected size of the {theme} picture: {source.size}. Check the crop values.")
    for suffix, width in WIDTHS.items():
        part = source.crop((0, TOP, width, BOTTOM))
        path = ROOT / f"docs/website/assets/smart-selection-{theme}{suffix}.png"
        part.save(path, optimize=True)
        edge = {part.getpixel((x, y)) for x in range(width) for y in (0, part.height - 1)}
        print(path.name, part.size, "background", ["#%02x%02x%02x" % color for color in sorted(edge)])
