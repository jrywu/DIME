"""Render the overview picture of the DIME logo.

Purpose: show the logo in docs/logo-variants/ at 256, 48, 32, 24 and 16 px,
on a light and on a dark background, with the LIME logo beside it.
scripts/make_dime_logo.py also uses the function screenshot() of this file.

Use:
    python scripts/render_logo_overview.py --lime <LimeLogo.png> [--zoom <file.png>]

--lime  A complete PNG file of the LIME logo with a transparent background.
--zoom  Also write an enlarged picture of the small sizes, to check the pixels.

The script needs Pillow and Microsoft Edge. Edge runs headless, so no window opens.
"""
import argparse
import base64
import io
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
FOLDER = Path(__file__).resolve().parent.parent / "docs" / "logo-variants"
SIZES = [256, 48, 32, 24, 16]
# Name, SVG file, small SVG file, largest size that uses the small file.
VARIANTS = [
    ("DIME", "dime-logo-a1-silver-blue-letters.svg", "dime-logo-a1-silver-blue-letters-small.svg", 24),
]
THEMES = [("light", "#ffffff", "#444"), ("dark", "#202024", "#ccc")]


def data_uri(data, mime):
    return f"data:{mime};base64,{base64.b64encode(data).decode()}"


def lime_uris(path):
    """Crop the empty border of the LIME logo and scale it to each size."""
    logo = Image.open(path).convert("RGBA")
    left, top, right, bottom = logo.getchannel("A").getbbox()
    side = max(right - left, bottom - top)
    square = Image.new("RGBA", (side, side), (255, 255, 255, 0))
    square.paste(logo.crop((left, top, right, bottom)),
                 ((side - right + left) // 2, (side - bottom + top) // 2))
    uris = {}
    for size in SIZES:
        buffer = io.BytesIO()
        square.resize((size, size), Image.LANCZOS).save(buffer, "PNG")
        uris[size] = data_uri(buffer.getvalue(), "image/png")
    return uris


def screenshot(html, width, height):
    """Render a page with headless Edge and return the picture with its transparency."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        source = Path(folder) / "page.html"
        shot = Path(folder) / "page.png"
        source.write_text(html, encoding="utf-8")
        subprocess.run([EDGE, "--headless=new", "--disable-gpu", "--no-first-run",
                        "--hide-scrollbars", "--force-device-scale-factor=1",
                        "--default-background-color=00000000",
                        f"--user-data-dir={Path(folder) / 'profile'}",
                        f"--window-size={width},{height}", f"--screenshot={shot}", source.as_uri()],
                       check=True, capture_output=True, timeout=90)
        return Image.open(shot).convert("RGBA")


def page(lime):
    rows = []
    for name, large, small, limit in VARIANTS:
        cells = []
        for _, back, ink in THEMES:
            for size in SIZES:
                svg = (FOLDER / (small if size <= limit else large)).read_bytes()
                pictures = "".join(
                    f'<img src="{uri}" width="{size}" height="{size}">'
                    for uri in (data_uri(svg, "image/svg+xml"), lime[size]))
                mark = "small drawing" if size <= limit else ""
                cells.append(f'<td style="background:{back};color:{ink}">'
                             f'<div class="pair">{pictures}</div><small>{mark}</small></td>')
        rows.append(f"<tr><th>{name}</th>{''.join(cells)}</tr>")
    heads = "".join(f"<th>{size} px<br>{theme}</th>" for theme, _, _ in THEMES for size in SIZES)
    return f"""<!doctype html><meta charset="utf-8"><style>
body{{margin:0;padding:16px;background:#e4e7ea;font:14px "Segoe UI";color:#222}}
table{{border-collapse:separate;border-spacing:4px;table-layout:fixed}}
th{{padding:4px 8px;font-weight:600;white-space:nowrap}}
td{{height:304px;padding:0 14px;position:relative}}
.pair{{display:flex;gap:16px;align-items:center;justify-content:center}} img{{display:block;flex:none}}
small{{position:absolute;left:0;right:0;bottom:10px;text-align:center;font-size:11px}}
</style><table><tr><th></th>{heads}</tr>{''.join(rows)}</table>
<p style="margin:8px 4px 0">In each cell: DIME logo on the left, LIME logo on the right.
All pictures are at their real size. "small drawing" marks the simpler SVG file.</p>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lime", required=True)
    parser.add_argument("--zoom")
    options = parser.parse_args()
    output = FOLDER / "dime-logo-overview.png"
    picture = screenshot(page(lime_uris(options.lime)), 2400, 700).convert("RGB")
    # Remove the empty area to the right and below.
    empty = Image.new("RGB", picture.size, picture.getpixel((picture.width - 1, picture.height - 1)))
    box = ImageChops.difference(picture, empty).getbbox()
    picture = picture.crop((0, 0, box[2] + 16, box[3] + 16))
    picture.save(output, optimize=True)
    print(output, picture.size)
    if options.zoom:
        picture.resize((picture.width * 4, picture.height * 4), Image.NEAREST).save(options.zoom)


if __name__ == "__main__":
    main()
