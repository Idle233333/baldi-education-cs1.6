"""菜单用 PNG，游戏里用 SPR。两边从同一张 COMIC_Pro 字图切字。"""

import json
import math
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "work/python-libs"))
from PIL import Image

BASE = Path(__file__).resolve().parents[1]
OUT = BASE / "source/original-fonts"
meta = json.loads((OUT / "comic-glyphs.json").read_text(encoding="utf8"))
atlas = Image.open(BASE / "extracted" / meta["atlas"]["extracted"]["files"][0]["path"]).convert("RGBA")
alpha = atlas.getchannel("A")
glyphs = {glyph_info["id"]: glyph_info for glyph_info in meta["glyphs"]}
width, height, baseline, left_padding = 32, 40, 28, 2
images = []
advances = []
# 空格也得有一帧和自己的字宽，不然后面的字就全串号了。
for code in range(32, 127):
    glyph_info = glyphs[code]
    cell = Image.new("L", (width, height), 0)
    advances.append(glyph_info["xAdvance"])
    if code != 32:
        x, y, w, h = [round(glyph_info[k]) for k in ("x", "y", "width", "height")]
        if min(x, y, w, h) < 0 or x + w > atlas.width or y + h > atlas.height:
            raise ValueError(("glyph outside official atlas", code, glyph_info))
        pixels = alpha.crop((x, y, x + w, y + h))
        cell.paste(
            pixels,
            (left_padding + round(glyph_info["xOffset"]), baseline - round(glyph_info["yOffset"])),
        )
    images.append(cell)
raw = bytearray(
    struct.pack(
        "<4siiifiiifi",
        b"IDSP",
        2,
        0,
        3,
        math.hypot(width, height) / 2,
        width,
        height,
        len(images),
        0.0,
        0,
    )
)
raw.extend(struct.pack("<H", 256))
raw.extend(bytes([255, 255, 255]) * 255 + bytes([0, 0, 255]))
for cell in images:
    raw.extend(struct.pack("<iiiii", 0, -width // 2, height // 2, width, height))
    raw.extend(bytes(0 if a else 255 for a in cell.tobytes()))
spr = BASE / "mod/cstrike/sprites/baldi_original/ui/font_comic.spr"
spr.parent.mkdir(parents=True, exist_ok=True)
spr.write_bytes(raw)
packed = Image.new("RGBA", (16 * width, 6 * height), (255, 255, 255, 0))
for i, cell in enumerate(images):
    glyph = Image.new("RGBA", (width, height), (255, 255, 255, 255))
    glyph.putalpha(cell)
    packed.paste(glyph, ((i % 16) * width, (i // 16) * height))
png = BASE / "mod/cstrike/gfx/baldi_original/ui/font_comic.png"
png.parent.mkdir(parents=True, exist_ok=True)
packed.save(png)
metrics = {
    "source": meta["source"],
    "atlas": meta["atlas"],
    "size": 24,
    "cell": [width, height],
    "baseline": baseline,
    "leftPadding": left_padding,
    "first": 32,
    "last": 126,
    "advances": advances,
    "sprite": str(spr.relative_to(BASE)),
    "image": str(png.relative_to(BASE)),
    "conversion": "Exact official glyph pixels, repositioned into 32x40 common-baseline cells; no resampling/redrawing.",
}
(OUT / "comic-metrics.json").write_text(json.dumps(metrics, indent=2), encoding="utf8")
header = """/* Official COMIC_Pro bitmap glyphs, source/original-fonts/comic-glyphs.json. */
#define BALDI_FONT_FIRST 32
#define BALDI_FONT_LAST 126
#define BALDI_FONT_SIZE 24.0f
#define BALDI_FONT_WIDTH 32
#define BALDI_FONT_HEIGHT 40
#define BALDI_FONT_BASELINE 28
#define BALDI_FONT_LEFT 2
"""
header += (
    "static const float baldi_font_advance[95] = {\n"
    + ",".join(str(float(v)) + "f" for v in advances)
    + "\n};\n"
)
(OUT / "comic-metrics.h").write_text(header, encoding="utf8")
print("Official font: 95 frames, 32x40,", len(raw), "bytes")
