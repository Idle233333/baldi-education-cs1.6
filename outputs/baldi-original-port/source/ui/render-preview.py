"""离线重放 C 端的绘制记录，拿实际 SPR 和 PNG 检查界面。"""

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "work/python-libs"))
from PIL import Image, ImageChops, ImageDraw

BASE = Path(__file__).resolve().parent
GAME = BASE.parents[1] / "mod/cstrike"
OUT = BASE / "previews"
OUT.mkdir(exist_ok=True)
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument(
    "--pause-only",
    action="store_true",
    help="Replay the pause-only trace from the current working directory.",
)
pause_only = parser.parse_args().pause_only
trace = Path("pause-draws.txt") if pause_only else BASE / "preview-draws.txt"
cache = {}


def asset(path, frame=0):
    key = (path, frame)
    if key in cache:
        return cache[key].copy()
    file = GAME / path
    if pause_only and file.suffix == ".spr" and (BASE / "sprites" / file.name).is_file():
        # 单测暂停时，优先看刚生成的那套图，省得把旧文件又验一遍。
        file = BASE / "sprites" / file.name
    if file.suffix == ".png":
        im = Image.open(file).convert("RGBA")
    else:
        data = file.read_bytes()
        n = struct.unpack_from("<H", data, 40)[0]
        palette = data[42 : 42 + 3 * n]
        offset = 42 + 3 * n
        for i in range(frame + 1):
            kind, x, y, w, h = struct.unpack_from("<iiiii", data, offset)
            offset += 20
            assert kind == 0
            pixels = data[offset : offset + w * h]
            offset += w * h
        im = Image.frombytes("P", (w, h), pixels)
        im.putpalette(palette)
        im.info["transparency"] = 255
        im = im.convert("RGBA")
    cache[key] = im
    return im.copy()


def tint(im, rgba):
    return ImageChops.multiply(im, Image.new("RGBA", im.size, tuple(rgba)))


def paste(im, x, y):
    layer = Image.new("RGBA", canvas.size)
    layer.alpha_composite(im, (x, y))
    if clip:
        mask = Image.new("L", canvas.size, 0)
        d = ImageDraw.Draw(mask)
        cx, cy, cw, ch = clip
        d.rectangle((cx, cy, cx + cw - 1, cy + ch - 1), fill=255)
        layer.putalpha(ImageChops.multiply(layer.getchannel("A"), mask))
    canvas.alpha_composite(layer)


def save():
    if name:
        canvas.convert("RGB").save(OUT / (name + ".png"))


canvas = None
name = None
clip = None
pause_order = {}
for line in trace.read_text().splitlines():
    parts = line.split()
    kind = parts[0]
    if kind == "FRAME":
        if pause_only and parts[1] not in ("pause", "pause-wide"):
            raise ValueError("Unexpected frame in pause-only trace")
        save()
        name = parts[1]
        canvas = Image.new("RGBA", (int(parts[2]), int(parts[3])), (0, 0, 0, 255))
        clip = None
    elif kind == "CLIP":
        clip = tuple(map(int, parts[1:]))
    elif kind == "UNCLIP":
        clip = None
    elif kind == "FILL":
        x, y, w, h, *rgba = map(int, parts[1:])
        paste(Image.new("RGBA", (w, h), tuple(rgba)), x, y)
    elif kind == "SPR":
        f, x, y, w, h, *rgba = map(int, parts[2:])
        paste(tint(asset(parts[1], f).resize((w, h), Image.Resampling.NEAREST), rgba), x, y)
        if name in ("pause", "pause-wide"):
            pause_order.setdefault(name, []).append(Path(parts[1]).stem)
    elif kind == "PIC":
        x, y, w, h, r, g, b, a, crop_left, crop_top, crop_right, crop_bottom, blend = map(int, parts[2:])
        im = asset(parts[1])
        if crop_right and crop_bottom:
            im = im.crop((crop_left, crop_top, crop_right, crop_bottom))
        if not blend:
            im.putalpha(255)
        paste(tint(im.resize((w, h), Image.Resampling.NEAREST), (r, g, b, a)), x, y)
save()


def pixels(image):
    # 新版 Pillow 把读取整帧像素的接口改了名，老版本仍然用 getdata。
    if hasattr(image, "get_flattened_data"):
        return image.get_flattened_data()
    return image.getdata()


def preview(frame):
    with Image.open(OUT / (frame + ".png")) as image:
        return image.convert("RGB")


if pause_only or pause_order:
    for frame, size in [("pause", (640, 480)), ("pause-wide", (1280, 720))]:
        order = pause_order[frame]
        assert (
            order.index("item_slots")
            < order.index("pause_yes")
            < order.index("pause_no")
            < order.index("cursor")
        )
        im = preview(frame)
        assert im.size == size
        w, h = size
        assert im.getpixel((w // 8, h // 2)) == (230, 230, 230)
        assert im.getpixel((w // 2, w // 64)) == (0, 255, 0)
        for baseline, width in [(-136, 234), (-86.5, 679.5), (-37, 391.5)]:
            y = round(h / 2 + baseline * w / 800)
            # 宽屏下道具名和标题挤在同一高度，只量标题所在的区域。
            half = round((width / 2 + 20) * w / 800)
            line = im.crop(
                (w // 2 - half, y - round(32 * w / 800), w // 2 + half, y + round(5 * w / 800))
            )
            bbox = ImageChops.difference(line, Image.new("RGB", line.size, (230, 230, 230))).getbbox()
            assert bbox and abs(bbox[2] - bbox[0] - width * w / 800) < w / 40, (frame, baseline, bbox)
        for x in (-158, 171.7031):
            cx, cy = round(w / 2 + x * w / 800), round(h / 2 + 62.4375 * w / 800)
            radius = round(w * 60 / 800)
            face = im.crop((cx - radius, cy - radius, cx + radius, cy + radius))
            assert face.getcolors(16) is None, (frame, x)
    print("PASS original pause heads and unobscured HUD at 4:3 and 16:9")
    if pause_only:
        sys.exit(0)
# 背景一黑一白。绿框外应该跟着变，槽底得一直白，选中格还得是红的。
dark, light = preview("inventory-white"), preview("inventory-contrast")
plate = (530, 4, 638, 44)
assert ImageChops.difference(dark.crop(plate), light.crop(plate)).getbbox() is None
assert dark.getpixel((514, 45)) != light.getpixel((514, 45))
assert dark.getpixel((586, 24)) == dark.getpixel((623, 24)) == (255, 255, 255)
assert (255, 0, 0) in pixels(dark.crop((535, 8, 560, 40)))
normal, seven, ok = map(preview, ("math-question", "math-hover-7", "math-hover-ok"))
for rect, active, idle in [((478, 130, 507, 157), seven, ok), ((478, 293, 557, 362), ok, seven)]:
    assert ImageChops.difference(normal.crop(rect), active.crop(rect)).getbbox()
    assert ImageChops.difference(normal.crop(rect), idle.crop(rect)).getbbox() is None
print("PASS preview pixels: white backing, red selection, outer transparency and Think Pad hover")
full, half, empty = map(preview, ("inventory-slot-1", "stamina-escape", "stamina-rest"))
green, red, bg = (0, 255, 0), (255, 0, 0), (230, 230, 230)
for frame, fill in [(full, 160), (half, 80), (empty, 0)]:
    row = [green] * fill + [red] * (160 - fill)
    assert list(pixels(frame.crop((240, 5, 400, 15)))) == row * 10
    for rect in [(240, 4, 400, 5), (240, 15, 400, 16), (15, 444, 135, 456), (10, 36, 200, 60)]:
        assert set(pixels(frame.crop(rect))) == {bg}
assert red in pixels(empty.crop((170, 20, 470, 60)))
assert red not in pixels(half.crop((170, 20, 470, 60)))
print("PASS preview pixels: Classic stamina, rest warning and hidden exit line")
print("Rendered production UI draw traces:", ", ".join(f.name for f in OUT.glob("*.png")))
