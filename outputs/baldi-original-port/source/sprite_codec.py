"""写 GoldSrc 的 IDSP v2 帧。角色和 HUD 共用调色板规则与透明色。"""

import math
import struct

from PIL import Image

MAX_FRAME_SIDE = 1024
TRANSPARENT = 255


def encode_sprite(images, label):
    width = max(frame.width for frame in images)
    height = max(frame.height for frame in images)
    if max(width, height) > MAX_FRAME_SIDE:
        raise ValueError(f"{label}: SPR frame exceeds {MAX_FRAME_SIDE} pixels ({width} x {height})")

    # 每帧各选各的颜色，巴迪一张嘴脸色也跟着变。先拼起来，只量化一次。
    atlas = Image.new("RGB", (width, height * len(images)))
    for row, frame in enumerate(images):
        atlas.paste(frame.convert("RGB"), (0, row * height))
    colors = atlas.quantize(colors=TRANSPARENT, method=Image.Quantize.MEDIANCUT)
    # 末尾那格蓝色留给透明像素，不能拿去画校服。
    palette = bytes((colors.getpalette() or [])[: 3 * TRANSPARENT]).ljust(
        3 * TRANSPARENT, b"\0"
    ) + bytes((0, 0, 255))
    radius = math.hypot(width, height) / 2
    raw = bytearray(
        struct.pack("<4siiifiiifiH", b"IDSP", 2, 0, 3, radius, width, height, len(images), 0.0, 0, 256)
    )
    raw.extend(palette)
    for frame in images:
        indexed = frame.convert("RGB").quantize(palette=colors, dither=Image.Dither.NONE)
        pixels = bytearray(indexed.tobytes())
        for i, alpha in enumerate(frame.getchannel("A").tobytes()):
            if alpha < 128:
                pixels[i] = TRANSPARENT
        # 奇数宽度要先取负再向下取整。换成 -(w // 2) 就会往右偏一格。
        raw.extend(
            struct.pack("<iiiii", 0, -frame.width // 2, frame.height // 2, frame.width, frame.height)
        )
        raw.extend(pixels)
    return raw, width, height
