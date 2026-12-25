"""Cut the pictures of the manual of the website from the source pictures.

Use:    python scripts/crop_manual_pictures.py
Input:  txt/website-source/manual/<source>.png, copies of the pictures in docs/ of the DIME 2.0 branch
Output: docs/website/assets/manual/<name>.png

The script only cuts. It does not change the size or the content of the pixels.
"""
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE, OUTPUT = ROOT / "txt/website-source/manual", ROOT / "docs/website/assets/manual"

# output name: (source name, left, top, right, bottom), without values for the complete picture
CROPS = {
    "candidates": ("CANDI_HORIZONTAL",),
    "candidates-open": ("CANDI_HORIZONTAL_EXPANDED",),
    "selection-mode": ("NewSettings_Array", 0, 0, 1036, 373),
    "selection-mode-phone": ("NewSettings_Array", 317, 202, 982, 373),
    "appearance": ("NewSettings_Appearance",),
    "appearance-phone": ("NewSettings_Appearance", 310, 0, 990, 455),
    "phrases": ("NewSettings_CustomPhrase",),
    "phrases-phone": ("NewSettings_CustomPhrase", 310, 0, 990, 637),
    "backup": ("NewSettings_Backup", 0, 30, 870, 420),
    "backup-phone": ("NewSettings_Backup", 310, 30, 825, 320),
    "tables": ("NewSettings_LoadTables",),
    "tables-phone": ("NewSettings_LoadTables", 310, 0, 990, 939),
}

for name, (source, *box) in CROPS.items():
    picture = Image.open(SOURCE / f"{source}.png").convert("RGB")
    if box:
        picture = picture.crop(box)
    picture.save(OUTPUT / f"{name}.png", optimize=True)
    print(name, picture.size)
