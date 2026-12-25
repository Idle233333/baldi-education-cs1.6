"""把 HUD 用的原图和动画按游戏里播放的顺序装进 SPR。"""

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / "work/python-libs"))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from PIL import Image
from sprite_codec import encode_sprite

BASE = Path(__file__).resolve().parent
OFFICIAL = BASE.parents[1] / "extracted"
OUT = BASE / "sprites"
OUT.mkdir(exist_ok=True)

# 这些是 sharedassets2 里的资源编号。按播放次序排，直接按编号排序会让嘴型乱跳。
# fmt: off
TALK_FRAMES = (
    1011, 908, 857, 1064, 912, 855, 732, 1056, 893, 780, 951, 708,
    1072, 705, 1036, 971, 961, 933, 877, 683, 868, 761, 749, 690,
)
FROWN_FRAMES = (
    771, 779, 706, 1066, 755, 937, 789, 992, 747, 898, 819, 715,
    785, 1057, 936, 859, 1013, 981, 862, 757, 752, 722, 713, 916,
    942, 1027, 1065, 825, 822, 920, 744, 816, 949, 836, 915, 815,
    956, 759, 910, 935, 950, 924, 820, 1031, 998, 970, 783, 1063,
    1077, 941, 1067, 905, 871, 850, 729, 1052, 689, 810, 721, 703,
    677, 1071, 847, 844, 826, 701, 827, 698, 845, 939, 919, 1010,
)
ROPE_FRAMES = (
    923, 934, 913, 856, 740, 987, 1046, 879, 707, 691, 1042, 863,
    821, 958, 799, 1008,
)
# fmt: on

sources = {
    "cursor": ["Sprite/sharedassets1.assets/227_CursorSprite_1.png"],
    "item_slots": ["Texture2D/sharedassets1.assets/57_ItemSlots.png"],
    "thinkpad": ["Texture2D/sharedassets2.assets/344_YCTP2_NoButtons.png"],
    "math_check": ["Texture2D/sharedassets1.assets/27_Check.png"],
    "math_x": ["Texture2D/sharedassets2.assets/358_X.png"],
    "math_wow": ["Texture2D/sharedassets2.assets/147_wow.png"],
    "math_what": ["Texture2D/sharedassets2.assets/227_what.png"],
    "math_bad": ["Texture2D/sharedassets2.assets/312_sorry2.png"],
    # sharedassets2 的 Baldi_Talk（556）每秒 60 帧，控制器 669 原速播放。
    # 24 帧正好 0.4 秒，巴迪没讲完就接着循环。
    "math_baldi": [
        f"Sprite/sharedassets2.assets/{n}_Baldi_Talk{i:04d}.png" for i, n in enumerate(TALK_FRAMES)
    ],
    # Baldi_Frown（547）录了 72 帧，控制器只开半速。按 30 帧播满 2.4 秒停在第 71 帧。
    # 待机动画 548 用的是皱眉的第 0 帧，拿说话的第一帧顶上就闭不上嘴了。
    "math_angry": [
        f"Sprite/sharedassets2.assets/{n}_Bald_Frown{i:04d}.png" for i, n in enumerate(FROWN_FRAMES)
    ],
    "jump_rope": [
        f"Sprite/sharedassets2.assets/{n}_Rope{i + 31:04d}.png" for i, n in enumerate(ROPE_FRAMES)
    ],
    "pause": ["Texture2D/sharedassets2.assets/421_Pause.png"],
    "win": ["Texture2D/sharedassets4.assets/2_win.png"],
}
# 右上角拿的是整张 64×64 的 RawImage。别裁透明边，不然同一枚硬币换个槽就挪窝。
for item, name in enumerate(
    [
        "471_EnergyFlavoredZestyBar",
        "269_YellowDoorLock",
        "414_Key",
        "333_BSODA",
        "404_Quarter",
        "193_Tape",
        "164_AlarmClockItem",
        "330_wd_nosquee",
        "377_SafetyScissors",
        "434_BootsIcon",
    ],
    start=1,
):
    sources[f"hud_item{item}"] = [f"Texture2D/sharedassets2.assets/{name}.png"]
for i, name in enumerate(["2_0", "4_1", "5_2", "6_3", "3_5", "7_99"]):
    sources[f"gameover_{i}"] = [f"Texture2D/sharedassets3.assets/{name}.png"]

# MathGame 里悬停和按下共用一张图。下面的编号来自 sharedassets2 的 Button.m_SpriteState。
highlight_ids = {
    "7": 709,
    "8": 1075,
    "9": 849,
    "4": 809,
    "5": 899,
    "6": 848,
    "1": 805,
    "2": 738,
    "3": 1045,
    "C": 900,
    "0": 697,
    "-": 731,
    "OK": 1035,
}
layout = json.loads((BASE.parent / "math-ui-layout.json").read_text(encoding="utf8"))
for element in layout["elements"]:
    label = element["name"]
    if not label.startswith("Button (") or not label.endswith(")"):
        continue
    key = label[8:-1]
    if key not in highlight_ids:
        continue
    sprite = "math_ok" if key == "OK" else "math_key_" + {"C": "clear", "-": "minus"}.get(key, key)
    normal = element["graphic"]["asset"]["files"][0]["path"]
    highlighted = f"Sprite/sharedassets2.assets/{highlight_ids[key]}_{key}.png"
    sources[sprite] = [normal, highlighted]
if sum(name.startswith("math_key_") or name == "math_ok" for name in sources) != len(highlight_ids):
    raise ValueError("Missing Think Pad buttons in the MathGame layout")

# 换图前 HUD 画的最后一帧，要接得上菜单的转头动画。
ui_files = {
    t["name"]: t["source"]
    for t in json.loads((BASE / "assets" / "manifest.json").read_text(encoding="utf8"))["textures"]
}
sources["load_spin"] = [ui_files[f"spin{i:04d}"] for i in range(48)]

# Windows 版暂停页的点头和摇头各 48 帧，别跟上面的加载动画混了。
pause_clips = {
    "pause_yes": ("Nod", 546, 670),
    "pause_no": ("HeadShake", 549, 671),
}
pause_frames = {
    entry["name"]: entry["files"][0]["path"]
    for entry in json.loads((OFFICIAL / "manifest.json").read_text(encoding="utf8"))["objects"]
    if entry["asset"] == "sharedassets2.assets"
    and entry["type"] == "Sprite"
    and entry["name"].startswith(("Nod", "HeadShake"))
}
for name, (prefix, clip, controller) in pause_clips.items():
    sources[name] = [pause_frames[f"{prefix}{i:04d}"] for i in range(48)]


def convert(paths):
    images = [Image.open(OFFICIAL / p).convert("RGBA") for p in paths]
    # 结局图有一大圈黑边。整张从 2048 缩到 512，保住构图也省下六张大图的空间。
    if paths[0].startswith("Texture2D/sharedassets3.assets/"):
        images = [im.resize((512, 512), Image.Resampling.NEAREST) for im in images]
    return encode_sprite(images, paths[0])


animation_metadata = {
    "load_spin": {
        "asset": "sharedassets1.assets",
        "clip_path_id": 131,
        "clip_key_rate": 48,
        "frame_order": list(range(22)) + list(range(21, 48)),
        "loop": True,
    },
    "math_baldi": {
        "asset": "sharedassets2.assets",
        "clip_path_id": 556,
        "controller_path_id": 669,
        "clip_key_rate": 60,
        "state_speed": 1,
        "effective_frame_rate": 60,
        "duration_seconds": 0.4,
        "loop": True,
        "enabled_when": "MathGameScript.baldiAudio.isPlaying",
    },
    "math_angry": {
        "asset": "sharedassets2.assets",
        "clip_path_id": 547,
        "controller_path_id": 669,
        "clip_key_rate": 60,
        "state_speed": 0.5,
        "effective_frame_rate": 30,
        "duration_seconds": 2.4,
        "loop": False,
        "hold_frame": 71,
        "idle_clip_path_id": 548,
        "idle_frame": 0,
    },
}

for name, (prefix, clip, controller) in pause_clips.items():
    animation_metadata[name] = {
        "asset": "sharedassets2.assets",
        "clip_path_id": clip,
        "controller_path_id": controller,
        "clip_key_rate": 60,
        "state_speed": 1,
        "effective_frame_rate": 60,
        "duration_seconds": 0.8,
        "loop": True,
        "idle_frame": 0,
        "enabled_when": "Highlighted",
    }

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument(
    "--pause-only",
    action="store_true",
    help="Build only the two animated pause buttons and retain other entries.",
)
args = parser.parse_args()
manifest_path = OUT / "manifest.json"
manifest = {
    "conversion": "Original pixels to palette GoldSrc SPR; no replacement drawing",
    "entries": [],
}
if args.pause_only and manifest_path.exists():
    manifest = json.loads(manifest_path.read_text(encoding="utf8"))
entries = {e["sprite"]: e for e in manifest["entries"]}
report = []
for name, paths in sources.items():
    if args.pause_only and name not in pause_clips:
        continue
    raw, width, height = convert(paths)
    (OUT / (name + ".spr")).write_bytes(raw)
    entry = {
        "sprite": name + ".spr",
        "sources": paths,
        "width": width,
        "height": height,
        "frames": len(paths),
        "bytes": len(raw),
    }
    if name in animation_metadata:
        entry["animation"] = animation_metadata[name]
    if name.startswith("math_key_") or name == "math_ok":
        entry["states"] = {"normal": 0, "highlighted": 1, "pressed": 1}
    entries[entry["sprite"]] = entry
    report.append(entry)
manifest["entries"] = list(entries.values())
manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf8")
print("Prepared", len(report), "HUD sprites")
for entry in report:
    print(entry["sprite"], entry["width"], entry["height"], entry["frames"], entry["bytes"])
