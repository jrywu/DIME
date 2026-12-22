# Make the DIME logo files: a blue keycap with DIME on a US dime.
# Run from any folder: python scripts/make_dime_logo.py
#   --blender PATH   Blender program. The default is the newest version in Program Files.
#   --keep-renders   Use the renders in txt/dime_logo_work again, and do not start Blender.
#
# The script needs Pillow, NumPy, SciPy and Blender 5.2 or later. It also needs the fonts of Windows.
# The source is src/image/Dime_Obverse_13.png, a United States Mint image. The script does not change this file.
# Source page: https://commons.wikimedia.org/wiki/File:Dime_Obverse_13.png
#
# Steps:
#   1. Make maps from the coin photo: tone (the photo), field (the flat area) and relief (for the light only).
#   2. Render the logo, the coin and the key with scripts/render_dime_logo.py. A GPU with OptiX needs about a minute.
#   3. Make the files below. Two runs can differ slightly in noise, because the renders are not exactly repeatable.
#
# Output files:
#   src/image/DIMELogo.ico             16, 20, 24, 32, 40, 48, 64, 128 and 256 pixels, 32-bit.
#   installer/wix/banner.bmp           WiX banner, 493 x 58 pixels, 24-bit.
#   docs/DIME_Logo.png                 README picture, 256 x 256 pixels.
#   txt/dime_logo_contact_sheet.png    Every size on light and dark backgrounds. Git does not track it.
#
# From 48 pixels up, the icon is the full render.
# At 40 pixels and below, the letters would blur. Those sizes combine the coin and a larger key with letters set by hand.
# At 16 pixels the key shows a single D. From 20 pixels up it shows DIME.
import argparse
import struct
import subprocess
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from scipy import ndimage

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src/image/Dime_Obverse_13.png"
ICON = ROOT / "src/image/DIMELogo.ico"
BANNER = ROOT / "installer/wix/banner.bmp"
README_LOGO = ROOT / "docs/DIME_Logo.png"
SHEET = ROOT / "txt/dime_logo_contact_sheet.png"
WORK = ROOT / "txt/dime_logo_work"
RENDER_SCRIPT = ROOT / "scripts/render_dime_logo.py"

ICON_SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)
# Windows stores small frames as bitmaps and large frames as PNG.
PNG_FRAME_MIN = 64
RENDER_PIXELS, RENDER_SAMPLES = 1300, 256

# Coin rim in the photo: center and radii of the ellipse, in photo pixels.
RIM_X, RIM_Y, RIM_RADIUS_X, RIM_RADIUS_Y = 996, 986, 969, 949
MAP_SIZE, MAP_RADIUS = 2048, 1000   # render_dime_logo.py uses the same values.

# Sharpening for the sizes that come from the full render.
SHARPEN = {48: 0.35, 64: 0.3, 128: 0.15}
# Small sizes: position and size of the key (left, top, width, height) and its letters, in pixels.
SMALL = {
    16: ((2, 2, 12, 12), "D"),
    20: ((1, 4, 18, 13), "DIME5"),
    24: ((2, 5, 20, 15), "DIME5"),
    32: ((3, 6, 26, 22), "DIME7"),
    40: ((6, 8, 28, 26), "DIME7"),
}
# No font is clear at these sizes, so each character here is one pixel.
LETTERS = {
    "D": ("#####.", "##..##", "##..##", "##..##", "##..##", "##..##", "#####."),
    "DIME5": ("##..#.#...#.###", "#.#.#.##.##.#..", "#.#.#.#.#.#.##.", "#.#.#.#...#.#..", "##..#.#...#.###"),
    "DIME7": ("####..##.##...##.####", "##.##.##.###.###.##..", "##.##.##.#######.##..", "##.##.##.##.#.##.###.",
              "##.##.##.##...##.##..", "##.##.##.##...##.##..", "####..##.##...##.####"),
}

BANNER_SIZE = (493, 58)
BANNER_LOGO = 56               # Logo diameter in the banner.
BANNER_LOGO_CENTER_X = 437
README_SIZE = 256

LIGHT = (243, 243, 243)
DARK = (32, 32, 32)


def make_maps():
    photo = Image.open(SOURCE).convert("RGBA")
    half = MAP_SIZE / 2
    scale_x, scale_y = RIM_RADIUS_X / MAP_RADIUS, RIM_RADIUS_Y / MAP_RADIUS
    # Turn the rim ellipse into a circle in the center of the map.
    flat = photo.transform(
        (MAP_SIZE, MAP_SIZE), Image.AFFINE,
        (scale_x, 0, RIM_X - half * scale_x, 0, scale_y, RIM_Y - half * scale_y), Image.BICUBIC)
    tone = np.asarray(flat.convert("L")).astype(float)
    y, x = np.mgrid[:MAP_SIZE, :MAP_SIZE]
    radius = np.hypot(x - half, y - half) / MAP_RADIUS

    # The field is bright and has no texture. Ignore small bright spots.
    mean = ndimage.uniform_filter(tone, 5)
    variance = ndimage.uniform_filter(tone * tone, 5) - mean * mean
    labels, _ = ndimage.label((mean > 236) & (variance < 25) & (radius < .95))
    keep = np.bincount(labels.ravel()) > 140
    keep[0] = False
    field = ndimage.binary_dilation(keep[labels], iterations=2)
    band = (radius > .905) & (radius < .95) & (mean < 80) & (variance < 60)
    band = ndimage.binary_dilation(ndimage.binary_opening(band, iterations=2), iterations=3)
    field = (field | band | (radius > .905)) & (radius < .945)
    # The head is the largest raised part. Remove field spots inside it.
    raised = ndimage.binary_opening(~field & (radius < .9), iterations=3)
    labels, _ = ndimage.label(raised)
    sizes = np.bincount(labels.ravel())
    sizes[0] = 0
    head = ndimage.binary_fill_holes(labels == sizes.argmax())
    field &= ~ndimage.binary_closing(head, iterations=12)
    field = ndimage.gaussian_filter(field.astype(float), 1.0)

    # The render makes the coin edge and the slope at the rim. Remove the dark lines of the photo there.
    clean = tone.copy()
    clean[band] = 190
    clean[ndimage.binary_dilation((radius > .93) & (mean < 110), iterations=4) & (radius > .93)] = 190
    clean[radius > .985] = 175

    # Raised parts get a rounded edge. This changes the light only.
    distance = ndimage.distance_transform_edt(np.pad(field < .5, 2))[2:-2, 2:-2]
    shape = lambda width: np.where(radius < .945, np.tanh(distance / width), 0)
    relief = ndimage.gaussian_filter(shape(9), 2.5) * .45 + ndimage.gaussian_filter(shape(150), 28) * .55

    WORK.mkdir(parents=True, exist_ok=True)
    Image.fromarray((field * 255).astype("uint8")).save(WORK / "field.png")
    Image.fromarray(clean.clip(0, 255).astype("uint8")).save(WORK / "tone.png")
    Image.fromarray((relief * 60000).astype("uint16")).save(WORK / "relief.png")


def find_blender():
    folder = Path("C:/Program Files/Blender Foundation")
    found = sorted(folder.glob("Blender */blender.exe"),
                   key=lambda path: [int(part) for part in path.parent.name.split()[1].split(".")])
    if not found:
        raise SystemExit("Blender is missing. Install it, or use --blender PATH.")
    return found[-1]


def render(blender):
    for scene in ("logo", "coin", "key"):
        output = WORK / f"{scene}.png"
        output.unlink(missing_ok=True)
        result = subprocess.run(
            [str(blender), "-b", "--python-exit-code", "1", "-P", str(RENDER_SCRIPT), "--",
             str(WORK), scene, str(RENDER_PIXELS), str(RENDER_SAMPLES)],
            capture_output=True, text=True, encoding="utf-8", errors="replace")
        if result.returncode or not output.exists():
            raise SystemExit(result.stdout[-3000:] + result.stderr[-3000:])


def load_render(scene):
    image = Image.open(WORK / f"{scene}.png").convert("RGBA")
    return image.crop(image.getchannel("A").point(lambda value: 255 if value > 8 else 0).getbbox())


def scale(image, size):
    # Scale with premultiplied alpha so transparent pixels do not darken the edge.
    data = np.asarray(image).astype("float32") / 255
    data[..., :3] *= data[..., 3:]
    data = np.stack([np.asarray(Image.fromarray(data[..., i]).resize(size, Image.LANCZOS)) for i in range(4)], -1)
    data[..., :3] /= data[..., 3:].clip(1e-4, 1)
    return Image.fromarray((data.clip(0, 1) * 255).round().astype("uint8"))


def logo_icon(logo, size):
    icon = scale(logo, (size, size))
    amount = SHARPEN.get(size, 0)
    if not amount:
        return icon
    # Sharpen the color only. The weights keep transparent pixels out of the result.
    data = np.asarray(icon).astype(float)
    weight = data[..., 3:] / 255
    blurred = (ndimage.gaussian_filter(data[..., :3] * weight, (.8, .8, 0))
               / (ndimage.gaussian_filter(weight, (.8, .8, 0)) + 1e-3))
    data[..., :3] += amount * (data[..., :3] - blurred)
    return Image.fromarray(data.clip(0, 255).round().astype("uint8"))


def small_icon(coin, key, size):
    (left, top, width, height), name = SMALL[size]
    data = np.asarray(scale(coin, (size, size))).astype(float)
    y, x = np.mgrid[:size, :size]
    radius = np.hypot((x + .5) / size * 2 - 1, (y + .5) / size * 2 - 1)
    # Make the silver lighter and more even, with a clear edge for light and dark backgrounds.
    data[..., :3] = (data[..., :3] - 128) * .9 + 152
    ring = radius > 1 - 2.4 / size
    data[ring, :3] = data[ring, :3] * .35 + np.array([112, 112, 108]) * .65
    # Add the contact shadow of the key.
    shadow = Image.new("L", (size, size))
    shadow.paste(170, (left, top, left + width, top + height))
    shadow = np.asarray(shadow.filter(ImageFilter.GaussianBlur(size * .035))) / 255
    data[..., :3] = data[..., :3].clip(0, 255) * (1 - shadow * .75)[..., None]
    icon = Image.fromarray(data.clip(0, 255).round().astype("uint8"))
    icon.alpha_composite(scale(key, (width, height)), (left, top))

    rows = LETTERS[name]
    letters_x = left + (width - len(rows[0])) // 2
    letters_y = top + max(1, round((height * .80 - len(rows)) / 2))
    for row, line in enumerate(rows):
        for column, character in enumerate(line):
            if character == "#":
                icon.putpixel((letters_x + column, letters_y + row), (255, 255, 255, 255))
    return icon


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


def make_banner(logo):
    banner = Image.new("RGB", BANNER_SIZE, (255, 255, 255))
    icon = scale(logo, (BANNER_LOGO, BANNER_LOGO))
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
    logo = Image.open(README_LOGO).convert("RGBA")
    font = ImageFont.load_default(14)
    gap = 16
    small = [frame for frame in frames if frame.size[0] <= 48]
    width = gap + sum(frame.size[0] + gap for frame in frames)
    width = max(width, gap + sum(frame.size[0] * 4 + gap for frame in small), BANNER_SIZE[0] + gap * 2)
    width = max(width, (README_SIZE + gap) * 2 + gap)
    height = (gap * 9 + 20 * 4 + (256 + 48 * 4) * 2 + BANNER_SIZE[1] + README_SIZE)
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
    label("docs/DIME_Logo.png, 256 x 256, on white and on the GitHub dark background")
    sheet.paste(on_background(logo, (255, 255, 255)), (gap, y))
    sheet.paste(on_background(logo, (13, 17, 23)), (gap * 2 + README_SIZE, y))
    sheet.crop((0, 0, width, y + README_SIZE + gap)).save(SHEET)


def main():
    parser = argparse.ArgumentParser(description="Make the DIME logo files.")
    parser.add_argument("--blender", type=Path)
    parser.add_argument("--keep-renders", action="store_true")
    options = parser.parse_args()
    if not options.keep_renders:
        make_maps()
        render(options.blender or find_blender())

    logo, coin, key = (load_render(scene) for scene in ("logo", "coin", "key"))
    write_icon(ICON, [small_icon(coin, key, size) if size in SMALL else logo_icon(logo, size)
                      for size in ICON_SIZES])
    make_banner(logo)
    scale(logo, (README_SIZE, README_SIZE)).save(README_LOGO, "PNG", optimize=True)
    make_sheet()
    for path in (ICON, BANNER, README_LOGO, SHEET):
        print(path.relative_to(ROOT), path.stat().st_size)


if __name__ == "__main__":
    main()
