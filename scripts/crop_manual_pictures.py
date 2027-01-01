"""Cut the pictures of the manual of the website from the source pictures.

Use:    python scripts/crop_manual_pictures.py
Input:  txt/website-source/manual/<source>-light.png and <source>-dark.png, pictures of DIME 2.0 in Windows 11
Output: docs/website/assets/manual/<name>-light.png and <name>-dark.png

The script only cuts. It does not change the size or the content of the pixels.
"""
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE, OUTPUT = ROOT / "txt/website-source/manual", ROOT / "docs/website/assets/manual"

# output name: (source name, left, top, right, bottom)
# The parts for phones end between two candidates.
CROPS = {
    "candidates": ("candidates", 0, 146, 1240, 320),
    "candidates-phone": ("candidates", 0, 146, 682, 320),
    "candidates-open": ("candidates-open", 0, 146, 1240, 598),
    "candidates-open-phone": ("candidates-open", 0, 146, 682, 598),
    "next-words": ("next-words", 0, 146, 1240, 320),
    "next-words-phone": ("next-words", 0, 146, 652, 320),
    "preselect": ("preselect", 0, 146, 1240, 320),
    "preselect-phone": ("preselect", 0, 146, 682, 320),
    "mark-word": ("mark-word", 0, 146, 1240, 226),
    "mark-word-phone": ("mark-word", 0, 146, 682, 226),
    "two-code": ("two-code", 0, 146, 1240, 320),
    "two-code-phone": ("two-code", 0, 146, 696, 320),
    "symbols": ("symbols", 0, 146, 1240, 320),
    "symbols-phone": ("symbols", 0, 146, 648, 320),
    "emoji": ("emoji", 0, 146, 1240, 598),
    "emoji-phone": ("emoji", 0, 146, 704, 598),
    "languages": ("languages", 14, 160, 1344, 808),
    "languages-phone": ("languages", 14, 160, 700, 808),
    "selection-mode": ("settings-mode", 614, 46, 1832, 596),
    "appearance": ("settings-appearance", 614, 46, 1832, 908),
    "phrases": ("settings-phrases", 614, 46, 1832, 980),
    "tables": ("settings-tables", 614, 46, 1832, 898),
    "backup": ("settings-backup", 614, 46, 1832, 606),
}

for name, (source, *box) in CROPS.items():
    for theme in ("light", "dark"):
        picture = Image.open(SOURCE / f"{source}-{theme}.png").convert("RGB").crop(box)
        picture.save(OUTPUT / f"{name}-{theme}.png", optimize=True)
    print(name, picture.size)
