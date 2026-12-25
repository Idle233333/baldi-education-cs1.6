"""把提取好的角色、道具和音效转成引擎能读的 SPR 和 WAV。"""

import array
import json
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "work/python-libs"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from PIL import Image
from sprite_codec import encode_sprite

BASE = Path(__file__).resolve().parents[1]
EXTRACTED = BASE / "extracted"
manifest = json.loads((EXTRACTED / "manifest.json").read_text(encoding="utf-8"))
records = manifest["objects"]
report = []


def find(kind, name):
    candidates = [
        r
        for r in records
        if r["type"] == kind and r["name"] == name and r["asset"] == "sharedassets2.assets"
    ]
    if not candidates:
        candidates = [r for r in records if r["type"] == kind and r["name"] == name]
    if len(candidates) != 1:
        raise ValueError((kind, name, len(candidates)))
    return candidates[0]


def sprite(target, names, kind="Texture2D"):
    refs = [find(kind, n) for n in names]
    images = [Image.open(EXTRACTED / r["files"][0]["path"]).convert("RGBA") for r in refs]
    # 袜子的两张图原来高 2048，Image_LoadSPR 只收 1024，超了就是一脸紫黑格。
    # 图缩一半，baldi_npc_scene.inc 里的比例翻倍，站着和躺着都得是同一双袜子。
    half_size = target.name == "crafters.spr"
    if half_size:
        images = [im.resize((im.width // 2, im.height // 2), Image.Resampling.BOX) for im in images]
    raw, width, height = encode_sprite(images, target)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(raw)
    report.append(
        {
            "target": str(target.relative_to(BASE)),
            "source_objects": [
                {"asset": r["asset"], "path_id": r["path_id"], "name": r["name"]} for r in refs
            ],
            "frames": len(images),
            "width": width,
            "height": height,
            "conversion": "Original RGBA pixels to 255-colour palette plus transparent index; no redrawing.",
        }
    )

    if half_size:
        report[-1]["conversion"] = (
            "Half-size source frames for Xash SPR limits, double entity scale, original alpha mask and 255-colour palette."
        )


def audio(target, name):
    r = find("AudioClip", name)
    src = EXTRACTED / r["files"][0]["path"]
    with wave.open(str(src), "rb") as wav:
        channels, rate, width = wav.getnchannels(), wav.getframerate(), wav.getsampwidth()
        frames = wav.readframes(wav.getnframes())
    if width != 2:
        raise ValueError("Expected 16-bit PCM: " + str(src))
    values = array.array("h", frames)
    mono = [round(sum(values[i : i + channels]) / channels) for i in range(0, len(values), channels)]
    output_rate = 22050
    count = round(len(mono) * output_rate / rate)
    converted = array.array("h")
    for i in range(count):
        # 两个采样点之间做线性插值，最后一个点别读到数组外面。
        x = i * rate / output_rate
        left = min(int(x), len(mono) - 1)
        right = min(left + 1, len(mono) - 1)
        converted.append(round(mono[left] * (1 - (x - left)) + mono[right] * (x - left)))
    target.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(target), "wb") as wav:
        wav.setparams((1, 2, output_rate, len(converted), "NONE", "not compressed"))
        wav.writeframes(converted.tobytes())
    report.append(
        {
            "target": str(target.relative_to(BASE)),
            "source_objects": [{"asset": r["asset"], "path_id": r["path_id"], "name": r["name"]}],
            "conversion": "Original sample converted to 22050 Hz mono 16-bit PCM.",
        }
    )


def main():
    dest = BASE / "mod/cstrike"
    sprites = dest / "sprites/baldi_original"
    sprite(sprites / "baldi.spr", ["Baldi_Slap%04d" % i for i in (0, 6, 12, 18, 24)])
    sprite(sprites / "notebook.spr", ["_nbGreen"])
    for name in ["_nbBlack", "_nbGreen", "_nbBlue", "_nbRed", "_nbYellow", "_nbCyan", "_nbSalmon"]:
        if any(r["type"] == "Texture2D" and r["name"] == name for r in records):
            sprite(sprites / (name.lower() + ".spr"), [name])
    for target, name in [
        ("principal", "Principal"),
        ("sweep", "Gotta Sweep Sprite"),
        ("bully", "bully_final"),
        ("plant", "Plant"),
        ("prize", "1PR_0"),
    ]:
        sprite(sprites / (target + ".spr"), [name])
    sprite(sprites / "playtime_none.spr", ["JumpRope_None"], kind="Sprite")
    sprite(sprites / "playtime.spr", ["JumpRope_" + str(i) for i in range(7)], kind="Sprite")
    sprite(
        sprites / "prize_angles.spr",
        ["1PR_" + str(i * 22.5).removesuffix(".0") for i in range(16)],
        kind="Sprite",
    )
    sprite(sprites / "crafters.spr", ["Crafters_Normal", "Crafters_Ohno"], kind="Sprite")
    sprite(sprites / "tutor_wave.spr", ["Baldi_Wave%04d" % i for i in range(0, 100, 4)])
    sprite(sprites / "tutor_talk.spr", ["Baldi_Talk%04d" % i for i in range(0, 24, 2)])
    for i, name in enumerate(
        [
            "EnergyFlavoredZestyBar",
            "YellowDoorLock",
            "Key",
            "BSODA",
            "Quarter",
            "Tape",
            "AlarmClockItem",
            "wd_nosquee",
            "SafetyScissors",
            "BootsIcon",
        ],
        1,
    ):
        sprite(sprites / "items" / ("item%d.spr" % i), [name], kind="Sprite")
    sprite(sprites / "items/bsoda_spray.spr", ["BSODA_Spray"], kind="Sprite")
    sprite(sprites / "items/alarm_drop.spr", ["AlarmClockDrop"], kind="Sprite")
    sprite(sprites / "items/tape_closed.spr", ["TapePlayerClosed"], kind="Sprite")
    sprite(sprites / "items/tape_open.spr", ["TapePlayerOpen"], kind="Sprite")
    sprite(sprites / "items/phone.spr", ["Phone"], kind="Sprite")
    for name in ["Plant", "papers", "food", "Notebooks", "pencils", "Globe", "ExitSign"]:
        sprite(sprites / ("static_" + name.lower() + ".spr"), [name], kind="Sprite")
    for target, name in {
        "slap": "BAL_Slap",
        "intro": "BAL_Hi",
        "correct": "BAL_Praise1",
        "all_notebooks": "BAL_AllNotebooks",
        "caught": "BAL_Screech",
        "door": "door_close",
        "school_music": "mus_School",
    }.items():
        audio(dest / "sound/baldi_original" / (target + ".wav"), name)
    for r in records:
        if r["type"] == "AudioClip":
            audio(
                dest / "sound/baldi_original/npc" / (r["name"].lower().replace(" ", "_") + ".wav"),
                r["name"],
            )
    (BASE / "media-conversion.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print("Converted original media:", len(report))


if __name__ == "__main__":
    main()
