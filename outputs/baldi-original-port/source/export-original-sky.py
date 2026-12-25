"""把 level2 天空盒的朝向、色调和曝光烘进 Xash 用的六张 TGA。"""

import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PACKAGE = HERE.parent
WORKSPACE = PACKAGE.parent.parent
p = argparse.ArgumentParser()
p.add_argument("--data", type=Path, default=WORKSPACE / "work/baldi-original/BALDI_Data")
p.add_argument("--libs", type=Path, default=WORKSPACE / "work/python-libs")
p.add_argument("--out", type=Path, default=PACKAGE / "mod/cstrike/gfx/env")
p.add_argument("--size", type=int, default=512)
args = p.parse_args()
if not 64 <= args.size <= 1024:
    p.error("--size must be between 64 and 1024")
sys.path.insert(0, str(args.libs))
import UnityPy
from PIL import Image, ImageDraw

# 面的朝向看 ref/gl/gl_warp.c 的 st_to_vec，排列看 ref/common/ref_skybox.c 的 r_skyTexOrder。
# rt、bk、lf、ft、up、dn 这套后缀在 engine/client/dll_int/ref_common.c 里。
GOLD_FACES = [
    ("rt", (3, -1, 2)),
    ("lf", (-3, 1, 2)),
    ("bk", (1, 3, 2)),
    ("ft", (-1, -3, 2)),
    ("up", (-2, -1, 3)),
    ("dn", (2, -1, -3)),
]
env = UnityPy.load(
    *(str(args.data / f) for f in ("level2", "sharedassets2.assets", "globalgamemanagers"))
)
level = next(f for f in env.files.values() if f.name == "level2")
shared = next(f for f in env.files.values() if f.name == "sharedassets2.assets")
settings = next(o for o in level.objects.values() if o.type.name == "RenderSettings")
mat_reader = settings.parse_as_object().m_SkyboxMaterial.deref()
material = mat_reader.parse_as_dict()
shader = mat_reader.parse_as_object().m_Shader.deref_parse_as_dict()
shader_name = shader["m_ParsedForm"]["m_Name"]
if shader_name != "Skybox/6 Sided":
    raise RuntimeError("Unexpected sky shader: " + shader_name)
props = material["m_SavedProperties"]
texenvs, floats, colors = map(dict, (props["m_TexEnvs"], props["m_Floats"], props["m_Colors"]))
rotation, exposure = floats["_Rotation"], floats["_Exposure"]
tint = [colors["_Tint"][k] for k in ("r", "g", "b")]
player = next(o.parse_as_dict() for o in env.objects if o.type.name == "PlayerSettings")
if player["m_ActiveColorSpace"] != 0:
    raise RuntimeError("Expected the official Gamma color space.")
# sharedassets2 的 Shader543 在 Gamma 空间里算 texture * _Tint.rgb * _Exposure * 2。
# 最后这个 2 是从 DXBC 对出来的，漏掉它整片天就暗一档。
gain = [v * 2.0 * exposure for v in tint]
images, source_records = {}, {}
for prop in ("_FrontTex", "_BackTex", "_LeftTex", "_RightTex", "_UpTex", "_DownTex"):
    texenv = texenvs[prop]
    ptr = texenv["m_Texture"]
    if ptr["m_FileID"] != 0:
        raise RuntimeError("Unexpected external sky texture reference")
    reader = shared.objects[ptr["m_PathID"]]
    tex = reader.parse_as_object()
    if tex.m_TextureFormat != 3 or tex.m_TextureSettings.m_FilterMode != 0:
        raise RuntimeError("Expected original point-filtered RGB24 sky texture")
    images[prop] = tex.image.convert("RGB")
    source_records[prop] = {
        "file": shared.name,
        "path_id": reader.path_id,
        "name": tex.m_Name,
        "size": list(images[prop].size),
        "pixel_sha256": hashlib.sha256(images[prop].tobytes()).hexdigest(),
        "filter": "point",
        "texture_format": "RGB24",
        "scale": texenv["m_Scale"],
        "offset": texenv["m_Offset"],
    }
pixels = {k: im.load() for k, im in images.items()}
cos_a, sin_a = math.cos(math.radians(rotation)), math.sin(math.radians(rotation))


def gold_direction(axis, u, v):
    # MakeSkyVec 先把 [-1, 1] 映到 [0, 1]，再翻转 t。
    basis = (u * 2 - 1, 1 - v * 2, 1)
    return tuple((1 if k > 0 else -1) * basis[abs(k) - 1] for k in axis)


def sample_unity(direction):
    x, y, z = direction
    ax, ay, az = abs(x), abs(y), abs(z)
    # 原着色器把 +X 标成左、-X 标成右，UnityPy 又是从上往下读行。
    # 左右看着别扭也别换，否则窗外的云就接不上了。
    if az >= ax and az >= ay:
        if z >= 0:
            prop, s, t = "_FrontTex", x / az, -y / az
        else:
            prop, s, t = "_BackTex", -x / az, -y / az
    elif ax >= ay:
        if x >= 0:
            prop, s, t = "_LeftTex", -z / ax, -y / ax
        else:
            prop, s, t = "_RightTex", z / ax, -y / ax
    elif y >= 0:
        prop, s, t = "_UpTex", x / ay, z / ay
    else:
        prop, s, t = "_DownTex", x / ay, -z / ay
    w, h = images[prop].size
    te = texenvs[prop]
    u = (s + 1) * 0.5 * te["m_Scale"]["x"] + te["m_Offset"]["x"]
    v = 1 - ((1 - t) * 0.5 * te["m_Scale"]["y"] + te["m_Offset"]["y"])
    col, row = min(w - 1, max(0, int(u * w))), min(h - 1, max(0, int(v * h)))
    rgb = pixels[prop][col, row]
    return tuple(min(255, max(0, round(rgb[k] * gain[k]))) for k in range(3))


def sample_world(gold):
    # Unity 的 (x,y,z) 对应 GoldSrc 的 (x,z,y)。
    # 顶点做的是 (cos*x-sin*z, sin*x+cos*z)，找原图像素得往回转。
    x, z, y = gold
    return sample_unity((cos_a * x + sin_a * z, y, -sin_a * x + cos_a * z))


args.out.mkdir(parents=True, exist_ok=True)
outputs, views = [], []
for suffix, axis in GOLD_FACES:
    im = Image.new("RGB", (args.size, args.size))
    im.putdata(
        [
            sample_world(gold_direction(axis, (x + 0.5) / args.size, (y + 0.5) / args.size))
            for y in range(args.size)
            for x in range(args.size)
        ]
    )
    dest = args.out / ("baldi_original" + suffix + ".tga")
    im.save(dest, compression=None)
    reopened = Image.open(dest)
    assert reopened.size == im.size and reopened.convert("RGB").tobytes() == im.tobytes()
    outputs.append(
        {
            "suffix": suffix,
            "file": str(dest.relative_to(PACKAGE)).replace("\\", "/"),
            "size": list(im.size),
            "sha256": hashlib.sha256(dest.read_bytes()).hexdigest(),
            "gold_direction_center": list(gold_direction(axis, 0.5, 0.5)),
            "center_rgb": list(sample_world(gold_direction(axis, 0.5, 0.5))),
            "tga_roundtrip_matches": True,
        }
    )
    views.append((suffix, im))
preview = Image.new("RGB", (768, 564), (24, 24, 24))
draw = ImageDraw.Draw(preview)
for i, (suffix, im) in enumerate(views):
    x, y = (i % 3) * 256, (i // 3) * 282
    preview.paste(im.resize((256, 256), Image.Resampling.NEAREST), (x, y + 26))
    draw.text((x + 8, y + 7), "baldi_original" + suffix, fill="white")
preview.save(HERE / "sky-preview.png")


# 立方体一共十二条接缝。采样会有小色差，整条边对不上多半是某个面翻反了。
def source_edge(prop, edge):
    im = images[prop]
    w, h = im.size
    xy = (
        [(0, y) for y in range(h)]
        if edge == "L"
        else [(w - 1, y) for y in range(h)]
        if edge == "R"
        else [(x, 0) for x in range(w)]
        if edge == "T"
        else [(x, h - 1) for x in range(w)]
    )
    return [im.getpixel(p) for p in xy]


joins = [
    ("Front", "R", "Left", "L", False),
    ("Front", "L", "Right", "R", False),
    ("Back", "R", "Right", "L", False),
    ("Back", "L", "Left", "R", False),
    ("Up", "B", "Front", "T", False),
    ("Up", "R", "Left", "T", True),
    ("Up", "L", "Right", "T", False),
    ("Up", "T", "Back", "T", True),
    ("Down", "T", "Front", "B", False),
    ("Down", "R", "Left", "B", False),
    ("Down", "L", "Right", "B", True),
    ("Down", "B", "Back", "B", True),
]
edge_checks = []
for a, e, b, f, reverse in joins:
    first, second = source_edge("_" + a + "Tex", e), source_edge("_" + b + "Tex", f)
    if reverse:
        second = second[::-1]
    difference = sum(abs(c - d) for p, q in zip(first, second) for c, d in zip(p, q)) / (len(first) * 3)
    edge_checks.append(
        {
            "faces": [a + e, b + f],
            "reverse": reverse,
            "mean_rgb_difference": round(difference, 6),
            "pass": difference < 6,
        }
    )
assert all(c["pass"] for c in edge_checks), "Original cube face orientation does not match"
metadata = {
    "skyname": "baldi_original",
    "scene": "level2",
    "render_settings_path_id": settings.path_id,
    "material": {
        "file": shared.name,
        "path_id": mat_reader.path_id,
        "name": material["m_Name"],
        "shader": shader_name,
    },
    "rotation_degrees": rotation,
    "exposure": exposure,
    "tint_rgb": tint,
    "color_space": "Gamma",
    "color_space_double": 2.0,
    "coordinate_transform": "Unity(x,y,z) -> GoldSrc(x,z,y)",
    "rotation_baked": True,
    "sampling": "original point sampling, clamped face coordinates",
    "xash_references": [
        "ref/gl/gl_warp.c: st_to_vec / MakeSkyVec",
        "ref/common/ref_skybox.c: r_skyTexOrder",
        "engine/client/dll_int/ref_common.c: r_skyBoxSuffix",
    ],
    "source_textures": source_records,
    "outputs": outputs,
    "source_edge_checks": edge_checks,
    "notes": [
        "Original RGB24 pixels only; no replacement sky imagery.",
        "Rotation and Gamma tint/exposure verified against original Shader543 DXBC.",
        "512px output preserves source texels when the 256px cube is rotated.",
    ],
}
(HERE / "sky-conversion.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf8")
print(
    json.dumps(
        {
            "sky": metadata["skyname"],
            "faces": len(outputs),
            "rotation": rotation,
            "size": args.size,
            "metadata": str(HERE / "sky-conversion.json"),
        }
    )
)
