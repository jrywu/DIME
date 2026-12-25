# Make the DIME logo files from the two SVG files of the logo: a silver coin with DIME in blue letters.
# Run from any folder: python scripts/make_dime_logo.py
#
# The script needs Pillow and Microsoft Edge. Edge renders the SVG files headless, so no window opens.
#
# Source files, in docs/logo-variants:
#   dime-logo-a1-silver-blue-letters.svg         The logo.
#   dime-logo-a1-silver-blue-letters-small.svg   The simpler drawing, with a single D, for 16 to 24 pixels.
#
# At 32, 40 and 48 pixels the letters are a darker blue, because thin letters look pale there.
#
# Output files:
#   src/image/DIMELogo.ico             16, 20, 24, 32, 40, 48, 64, 128 and 256 pixels, 32-bit.
#   installer/wix/banner.bmp           WiX banner, 493 x 58 pixels, 24-bit.
#   docs/DIME_Logo.png                 README picture, 256 x 256 pixels.
#   txt/dime_logo_contact_sheet.png    Every size on light and dark backgrounds. Git does not track it.
import base64
import struct
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from render_logo_overview import screenshot

ROOT = Path(__file__).resolve().parent.parent
LOGO = ROOT / "docs/logo-variants/dime-logo-a1-silver-blue-letters.svg"
SMALL_LOGO = ROOT / "docs/logo-variants/dime-logo-a1-silver-blue-letters-small.svg"
ICON = ROOT / "src/image/DIMELogo.ico"
BANNER = ROOT / "installer/wix/banner.bmp"
DIALOG = ROOT / "installer/wix/DialogBG.bmp"   # Only for the contact sheet. It has no logo.
README_LOGO = ROOT / "docs/DIME_Logo.png"
SHEET = ROOT / "txt/dime_logo_contact_sheet.png"

ICON_SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)
# Windows stores small frames as bitmaps and large frames as PNG.
PNG_FRAME_MIN = 64
SMALL_MAX = 24                 # Largest size that uses the small drawing.
# Thin letters look pale up to this size, so they get a darker blue there.
DARK_INK_MAX = 48
DARK_INK = {"#2a609a": "#123f73", "#0f3460": "#0a2545"}

BANNER_SIZE = (493, 58)
BANNER_LOGO = 56               # Logo diameter in the banner.
BANNER_LOGO_CENTER_X = 437
README_SIZE = 256

LIGHT = (243, 243, 243)
DARK = (32, 32, 32)


def render(sizes):
    # Render each size directly from the SVG file, so the edges stay sharp. Return a picture for each size.
    images, places, x = "", {}, 0
    for size in sizes:
        svg = (SMALL_LOGO if size <= SMALL_MAX else LOGO).read_text(encoding="utf-8-sig")
        if SMALL_MAX < size <= DARK_INK_MAX:
            for blue, dark in DARK_INK.items():
                svg = svg.replace(blue, dark)
        svg = base64.b64encode(svg.encode()).decode()
        images += (f'<img src="data:image/svg+xml;base64,{svg}" width="{size}" height="{size}" '
                   f'style="position:absolute;top:0;left:{x}px">')
        places[size] = (x, 0, x + size, size)
        x += size + 8
    picture = screenshot(f'<!doctype html><body style="margin:0">{images}', max(x, 600), 400)
    return {size: picture.crop(place) for size, place in places.items()}


def bitmap_frame(image):
    # A 32-bit bitmap frame has BGRA rows from bottom to top, then a 1-bit mask.
    size = image.size[0]
    flipped = image.transpose(Image.FLIP_TOP_BOTTOM)
    red, green, blue, alpha = flipped.split()
    pixels = Image.merge("RGBA", (blue, green, red, alpha)).tobytes()
    transparent = alpha.point(lambda value: 255 if value == 0 else 0).convert("1")
    row = (size + 31) // 32 * 4
    mask = b"".join(
        transparent.crop((0, y, size, y + 1)).tobytes().ljust(row, b"\0") for y in range(size))
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(pixels) + len(mask), 0, 0, 0, 0)
    return header + pixels + mask


def png_frame(image):
    data = BytesIO()
    image.save(data, "PNG", optimize=True)
    return data.getvalue()


def write_icon(path, images):
    frames = [png_frame(image) if image.size[0] >= PNG_FRAME_MIN else bitmap_frame(image)
              for image in images]
    offset = 6 + 16 * len(frames)
    entries = b""
    for image, frame in zip(images, frames):
        size = image.size[0] % 256   # The icon format stores 256 as 0.
        entries += struct.pack("<BBBBHHII", size, size, 0, 0, 1, 32, len(frame), offset)
        offset += len(frame)
    path.write_bytes(struct.pack("<HHH", 0, 1, len(frames)) + entries + b"".join(frames))


def read_icon(path):
    # Read the frames back from the file, so the contact sheet shows the final data.
    data = path.read_bytes()
    count = struct.unpack_from("<H", data, 4)[0]
    frames = []
    for index in range(count):
        length, offset = struct.unpack_from("<II", data, 6 + 16 * index + 8)
        frame = data[offset:offset + length]
        if frame[:4] == b"\x89PNG":
            frames.append(Image.open(BytesIO(frame)).convert("RGBA"))
        else:
            size = struct.unpack_from("<i", frame, 4)[0]
            blue, green, red, alpha = Image.frombytes(
                "RGBA", (size, size), frame[40:40 + size * size * 4]).split()
            frames.append(Image.merge("RGBA", (red, green, blue, alpha)).transpose(Image.FLIP_TOP_BOTTOM))
    return frames


def make_banner(icon):
    banner = Image.new("RGB", BANNER_SIZE, (255, 255, 255))
    position = (BANNER_LOGO_CENTER_X - BANNER_LOGO // 2, (BANNER_SIZE[1] - BANNER_LOGO) // 2)
    banner.paste(icon, position, icon)
    banner.save(BANNER, "BMP")


def on_background(image, color, zoom=1):
    tile = Image.new("RGBA", image.size, color + (255,))
    tile.alpha_composite(image)
    if zoom > 1:
        tile = tile.resize((image.size[0] * zoom, image.size[1] * zoom), Image.NEAREST)
    return tile.convert("RGB")


def make_sheet():
    frames = read_icon(ICON)
    banner = Image.open(BANNER).convert("RGB")
    dialog = Image.open(DIALOG).convert("RGB")
    logo = Image.open(README_LOGO).convert("RGBA")
    font = ImageFont.load_default(14)
    gap = 16
    small = [frame for frame in frames if frame.size[0] <= 48]
    width = gap + sum(frame.size[0] + gap for frame in frames)
    width = max(width, gap + sum(frame.size[0] * 4 + gap for frame in small), BANNER_SIZE[0] + gap * 2)
    width = max(width, (README_SIZE + gap) * 2 + gap)
    height = (gap * 11 + 20 * 5 + (256 + 48 * 4) * 2 + BANNER_SIZE[1] + dialog.size[1] + README_SIZE)
    sheet = Image.new("RGB", (width, height), (128, 128, 128))
    draw = ImageDraw.Draw(sheet)
    y = gap

    def label(text):
        nonlocal y
        draw.text((gap, y), text, fill=(255, 255, 255), font=font)
        y += 20

    label("src/image/DIMELogo.ico at actual size: " + ", ".join(str(f.size[0]) for f in frames))
    for color in (LIGHT, DARK):
        draw.rectangle((0, y, width, y + 256 + gap), fill=color)
        x = gap
        for frame in frames:
            sheet.paste(on_background(frame, color), (x, y + gap // 2 + 256 - frame.size[1]))
            x += frame.size[0] + gap
        y += 256 + gap
    y += gap
    label("Sizes 16 to 48, magnified 4 times")
    for color in (LIGHT, DARK):
        draw.rectangle((0, y, width, y + 48 * 4 + gap), fill=color)
        x = gap
        for frame in small:
            sheet.paste(on_background(frame, color, 4), (x, y + gap // 2 + (48 - frame.size[1]) * 4))
            x += frame.size[0] * 4 + gap
        y += 48 * 4 + gap
    y += gap
    label("installer/wix/banner.bmp, 493 x 58")
    sheet.paste(banner, (gap, y))
    y += BANNER_SIZE[1] + gap
    label("installer/wix/DialogBG.bmp, 493 x 312, has no logo and is not changed")
    sheet.paste(dialog, (gap, y))
    y += dialog.size[1] + gap
    label("docs/DIME_Logo.png, 256 x 256, on white and on the GitHub dark background")
    sheet.paste(on_background(logo, (255, 255, 255)), (gap, y))
    sheet.paste(on_background(logo, (13, 17, 23)), (gap * 2 + README_SIZE, y))
    sheet.crop((0, 0, width, y + README_SIZE + gap)).save(SHEET)


def main():
    images = render(sorted({*ICON_SIZES, BANNER_LOGO, README_SIZE}))
    write_icon(ICON, [images[size] for size in ICON_SIZES])
    make_banner(images[BANNER_LOGO])
    images[README_SIZE].save(README_LOGO, "PNG", optimize=True)
    make_sheet()
    for path in (ICON, BANNER, README_LOGO, SHEET):
        print(path.relative_to(ROOT), path.stat().st_size)


if __name__ == "__main__":
    main()
