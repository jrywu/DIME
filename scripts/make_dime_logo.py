# Make the DIME logo files from the United States Mint picture of the dime obverse.
# Run from the repository root: python scripts/make_dime_logo.py
# The script needs Pillow. It reads src/image/Dime_Obverse_13.png and does not change it.
# Source page: https://commons.wikimedia.org/wiki/File:Dime_Obverse_13.png
#
# Output files:
#   src/image/DIMELogo.ico             16, 20, 24, 32, 40, 48, 64, 128 and 256 pixels, 32-bit.
#   installer/wix/banner.bmp           WiX banner, 493 x 58 pixels, 24-bit.
#   docs/DIME_Logo.png                 README picture, 256 x 256 pixels.
#   txt/dime_logo_contact_sheet.png    Every size on light and dark backgrounds.
#
# From 48 pixels up, the icon is the full coin photo.
# At 40 pixels and below, the photo blurs. Those sizes use a simple version.
# The simple version cuts the head out of the same photo and makes it larger.
# It has no lettering, a wider rim and stronger contrast.
# The script crops, scales, sharpens and changes contrast. It does not draw the face.
import struct
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src/image/Dime_Obverse_13.png"
ICON = ROOT / "src/image/DIMELogo.ico"
BANNER = ROOT / "installer/wix/banner.bmp"
README_LOGO = ROOT / "docs/DIME_Logo.png"
SHEET = ROOT / "txt/dime_logo_contact_sheet.png"

ICON_SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)
# Rim width in pixels for each simple size. The photo rim is thinner than one pixel there.
SIMPLE_RIM = {16: 1.2, 20: 1.4, 24: 1.6, 32: 2.0, 40: 2.4}
# Sharpening for the photo sizes: (radius, percent).
PHOTO_SHARPEN = {48: (0.6, 90), 64: (0.6, 70), 128: (0.7, 40)}
# Windows stores small frames as bitmaps and large frames as PNG.
PNG_FRAME_MIN = 64

# These values are fractions of the cropped coin width.
HEAD_CENTER = (0.530, 0.455)   # Center of the circle around the head without the neck.
HEAD_RADIUS = 0.339
HEAD_FILL = 0.84               # Head circle radius as a fraction of the radius inside the rim.
HEAD_GAMMA = 2.2               # A larger value makes the head darker.
FIELD_SEED = (0.88, 0.25)      # A point on the flat field of the coin.
HEAD_SEED = (0.50, 0.50)       # A point on the head.
FIELD_LEVEL = 232              # Pixels at or above this brightness belong to the field.

FIELD_COLOR = (247, 246, 242)  # Field color of the photo.
RIM_DARK = (58, 58, 56)
RIM_BAND = (120, 120, 118)
SUPERSAMPLE = 8

BANNER_SIZE = (493, 58)
BANNER_COIN = 50               # Coin diameter in the banner.
BANNER_COIN_CENTER_X = 437
README_SIZE = 256

LIGHT = (243, 243, 243)
DARK = (32, 32, 32)


def scale(image, size):
    # Scale with premultiplied alpha so transparent pixels do not darken the edge.
    return image.convert("RGBa").resize((size, size), Image.LANCZOS).convert("RGBA")


def load_coin():
    source = Image.open(SOURCE).convert("RGBA")
    left, top, right, bottom = source.getchannel("A").getbbox()
    side = max(right - left, bottom - top)
    x = (left + right - side) // 2
    y = (top + bottom - side) // 2
    return source.crop((x, y, x + side, y + side))


def head_mask(coin):
    # Find the head as the dark region that the bright field surrounds.
    # The letters are separate regions, so the mask does not include them.
    size = 1000
    gray = scale(coin, size).convert("L")
    seed = lambda point: (int(point[0] * size), int(point[1] * size))
    field = gray.point(lambda value: 255 if value >= FIELD_LEVEL else 0)
    if field.getpixel(seed(FIELD_SEED)) != 255 or field.getpixel(seed(HEAD_SEED)) != 0:
        raise SystemExit("The seed points do not match the source picture.")
    ImageDraw.floodfill(field, seed(FIELD_SEED), 128)
    # Bright spots inside the head do not connect to the field. Keep them in the head.
    relief = field.point(lambda value: 0 if value == 128 else 255)
    ImageDraw.floodfill(relief, seed(HEAD_SEED), 128)
    mask = relief.point(lambda value: 255 if value == 128 else 0)
    # Close small gaps, then give the mask a soft edge.
    mask = mask.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1.5))
    return mask.resize(coin.size, Image.LANCZOS)


def stronger_contrast(image):
    # Darken the middle tones of the head. The outline stays dark.
    table = [round(255 * min(1.0, max(0.0, (value - 30) / 225)) ** HEAD_GAMMA) for value in range(256)]
    red, green, blue, alpha = image.split()
    return Image.merge("RGBA", (red.point(table), green.point(table), blue.point(table), alpha))


def photo_icon(coin, size):
    icon = scale(coin, size)
    if size in PHOTO_SHARPEN:
        radius, percent = PHOTO_SHARPEN[size]
        icon = sharpen(icon, radius, percent)
    return icon


def sharpen(icon, radius, percent):
    # Sharpen the color only. Keep the smooth edge of the alpha channel.
    alpha = icon.getchannel("A")
    result = icon.convert("RGB").filter(ImageFilter.UnsharpMask(radius, percent, 0))
    result.putalpha(alpha)
    return result


def disc(size, radius, fill):
    image = Image.new("L", (size, size), 0)
    center = size / 2
    box = (center - radius, center - radius, center + radius - 1, center + radius - 1)
    ImageDraw.Draw(image).ellipse(box, fill=fill)
    return image


def simple_icon(coin, mask, size):
    # Draw at a larger size, then scale down for smooth edges.
    big = size * SUPERSAMPLE
    outer = big / 2
    rim = SIMPLE_RIM[size] * SUPERSAMPLE
    inner = outer - rim

    # Cut the circle around the head and make it fill the area inside the rim.
    side = coin.size[0]
    reach = HEAD_RADIUS * side / HEAD_FILL
    box = tuple(round(value) for value in (
        HEAD_CENTER[0] * side - reach, HEAD_CENTER[1] * side - reach,
        HEAD_CENTER[0] * side + reach, HEAD_CENTER[1] * side + reach))
    head_size = round(inner * 2)
    head = stronger_contrast(scale(coin.crop(box), head_size))
    head_alpha = mask.crop(box).resize((head_size, head_size), Image.LANCZOS)

    canvas = Image.new("RGB", (big, big), RIM_DARK)
    canvas.paste(RIM_BAND, mask=disc(big, outer - rim * 0.22, 255))
    canvas.paste(RIM_DARK, mask=disc(big, inner + rim * 0.28, 255))
    canvas.paste(FIELD_COLOR, mask=disc(big, inner, 255))
    offset = round(outer - head_size / 2)
    inside = disc(big, inner, 255).crop((offset, offset, offset + head_size, offset + head_size))
    canvas.paste(head.convert("RGB"), (offset, offset), ImageChops.multiply(head_alpha, inside))

    canvas.putalpha(disc(big, outer, 255))
    return sharpen(scale(canvas, size), 0.5, 60)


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


def make_banner(coin):
    banner = Image.new("RGB", BANNER_SIZE, (255, 255, 255))
    icon = photo_icon(coin, BANNER_COIN)
    icon = sharpen(icon, 0.6, 90)
    position = (BANNER_COIN_CENTER_X - BANNER_COIN // 2, (BANNER_SIZE[1] - BANNER_COIN) // 2)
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
    coin = load_coin()
    mask = head_mask(coin)
    images = [simple_icon(coin, mask, size) if size in SIMPLE_RIM else photo_icon(coin, size)
              for size in ICON_SIZES]
    write_icon(ICON, images)
    make_banner(coin)
    photo_icon(coin, README_SIZE).save(README_LOGO, "PNG", optimize=True)
    SHEET.parent.mkdir(exist_ok=True)
    make_sheet()
    for path in (ICON, BANNER, README_LOGO, SHEET):
        print(path.relative_to(ROOT), path.stat().st_size)


if __name__ == "__main__":
    main()
