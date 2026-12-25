"""地标和精灵坐标一起导，查位置偏差时省得来回翻场景。"""

import json
import pathlib
import sys

sys.path.insert(
    0, str(pathlib.Path(__file__).resolve().parents[1] / "outputs/baldi-original-port/source")
)
from level_geometry import load_school

level = load_school()
landmarks, sprite_records = level.landmarks()
(level.out / "original-landmarks.json").write_text(
    json.dumps({"landmarks": landmarks, "sprites": sprite_records}, indent=2), encoding="utf8"
)
print("LANDMARKS", landmarks)
print(
    "SPRITES",
    [
        (r["name"], r["sprite_name"], r["gold"], r["world_height"], r["ancestry"][:3])
        for r in sprite_records
    ],
)
