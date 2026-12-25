"""终端只看前五条，门、拾取点和触发器的完整记录都在 gameplay-probe.json 里。"""

import json
import pathlib
import sys

sys.path.insert(
    0, str(pathlib.Path(__file__).resolve().parents[1] / "outputs/baldi-original-port/source")
)
from level_geometry import load_school

level = load_school()
result = []
for r in level.scene.objects.values():
    if r.type.name == "MonoBehaviour":
        d = r.parse_as_object(check_read=False)
        g = d.m_GameObject.m_PathID
        try:
            sn = d.m_Script.deref_parse_as_object().m_Name
        except Exception:
            sn = "?"
        if sn in [
            "DoorScript",
            "SwingingDoorScript",
            "CraftersTriggerScript",
            "PickupScript",
            "FacultyTriggerScript",
        ]:
            dd = r.parse_as_dict(check_read=False)
            result.append(
                {
                    "id": r.path_id,
                    "go": g,
                    "name": level.objects[g].m_Name,
                    "script": sn,
                    "data": dd,
                    "raw_length": len(r.get_raw_data()),
                }
            )
print(json.dumps(result[:5], indent=2))
(level.out / "gameplay-probe.json").write_text(json.dumps(result, indent=2), encoding="utf8")
