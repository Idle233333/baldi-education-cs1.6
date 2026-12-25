"""把 Unity 对象按类型和资源文件分开放，同名资源用 path ID 区分。"""

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "work/python-libs"))
import UnityPy


def safe(value):
    return re.sub(r"[^A-Za-z0-9_.-]+", "_", value)[:120] or "unnamed"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", default=str(ROOT / "work/baldi-original/BALDI_Data"))
    parser.add_argument("--out", default=str(Path(__file__).resolve().parents[1] / "extracted"))
    args = parser.parse_args()
    dest = Path(args.out)
    dest.mkdir(parents=True, exist_ok=True)
    env = UnityPy.load(args.data)
    records, errors, skipped = [], [], []
    for obj in env.objects:
        kind = obj.type.name
        if kind not in ("Texture2D", "Sprite", "AudioClip", "Mesh", "TextAsset"):
            continue
        record = {"asset": obj.assets_file.name, "path_id": obj.path_id, "type": kind}
        try:
            data = obj.read()
            record["name"] = data.m_Name
            # 运行时才填的字库有时宽高都是零，存成图片也只有个空壳。
            if kind == "Texture2D" and (data.m_Width == 0 or data.m_Height == 0):
                skipped.append(
                    {**record, "reason": "Zero-size runtime font texture; no stored pixel data."}
                )
                continue
            folder = dest / kind / safe(obj.assets_file.name)
            folder.mkdir(parents=True, exist_ok=True)
            basename = str(obj.path_id) + "_" + safe(data.m_Name)
            files = []
            if kind in ("Texture2D", "Sprite"):
                image = data.image
                output = folder / (basename + ".png")
                image.save(output)
                files.append(output)
                record["width"], record["height"] = image.size
            elif kind == "AudioClip":
                for sample, raw in data.samples.items():
                    output = folder / (basename + "__" + safe(sample))
                    output.write_bytes(raw)
                    files.append(output)
                if not files:
                    raise ValueError("Audio decoder returned no samples")
                record["frequency"] = data.m_Frequency
                record["channels"] = data.m_Channels
            elif kind == "Mesh":
                output = folder / (basename + ".obj")
                output.write_text(data.export(), encoding="utf-8")
                files.append(output)
                record["note"] = (
                    "UnityPy OBJ export uses its own X-axis mirror. Scene converter reads raw mesh instead."
                )
            else:
                output = folder / (basename + ".txt")
                raw = data.m_Script
                output.write_bytes(
                    raw.encode("utf-8", errors="surrogateescape") if isinstance(raw, str) else raw
                )
                files.append(output)
            record["files"] = [
                {
                    "path": str(f.relative_to(dest)).replace("\\", "/"),
                    "sha256": hashlib.sha256(f.read_bytes()).hexdigest(),
                    "bytes": f.stat().st_size,
                }
                for f in files
            ]
            records.append(record)
        except Exception as ex:
            errors.append({**record, "error": str(ex)})
    source_hashes = {
        p.name: hashlib.sha256(p.read_bytes()).hexdigest()
        for p in Path(args.data).iterdir()
        if p.is_file()
    }
    manifest = {
        "source": "Official Basically Games 1.4.3 Windows 32-bit patched download",
        "unitypy": UnityPy.__version__,
        "source_hashes": source_hashes,
        "objects": records,
        "skipped": skipped,
        "errors": errors,
    }
    (dest / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    from collections import Counter

    print(
        json.dumps(
            {
                "exported": dict(Counter(r["type"] for r in records)),
                "skipped_empty_textures": len(skipped),
                "errors": len(errors),
            },
            indent=2,
        )
    )
    for err in errors[:8]:
        print(err)


if __name__ == "__main__":
    main()
