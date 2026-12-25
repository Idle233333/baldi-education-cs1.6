"""把角色、巡逻点和校长室的碰撞范围放一起，查抓人判定时能对上坐标。"""

import itertools
import json
import pathlib
import sys

sys.path.insert(
    0, str(pathlib.Path(__file__).resolve().parents[1] / "outputs/baldi-original-port/source")
)
from level_geometry import add, load_school, transform_point, xyz

level = load_school()
manifest = json.loads((level.out / "scene-manifest.json").read_text("utf8"))
result = {"scale": level.scale, "npcs": [], "office": [], "wander": []}
for r in level.scene.objects.values():
    if r.type.name in ["NavMeshAgent", "MonoBehaviour"]:
        try:
            d = r.parse_as_object()
            g = d.m_GameObject.m_PathID
            if r.type.name == "NavMeshAgent":
                level.components[g]["NavMeshAgent"] = (r, d)
        except Exception:
            pass
for g, go in level.objects.items():
    name = go.m_Name
    if g not in level.transform_ids:
        continue
    if name in [
        "Baldi",
        "Principal of the Thing",
        "Playtime",
        "Gotta Sweep",
        "1st Prize",
        "Its a Bully",
        "Arts and Crafters",
    ]:
        rec = {
            "id": g,
            "name": name,
            "unity": level.position(g),
            "gold": level.to_gold(level.position(g)),
            "active": level.active(g),
            "sprites": [r for r in manifest["sprites"] if name in r["ancestry"]],
        }
        if "NavMeshAgent" in level.components[g]:
            rec["NavMeshAgent"] = level.components[g]["NavMeshAgent"][0].parse_as_dict()
        result["npcs"].append(rec)
    if (
        any("Office" in a or "Principal" in a for a in level.ancestry(g))
        and "BoxCollider" in level.components[g]
    ):
        r, d = level.components[g]["BoxCollider"]
        wm = level.world_matrix(level.transform_ids[g])
        ct = xyz(d.m_Center)
        sz = xyz(d.m_Size)
        points = [
            level.to_gold(transform_point(wm, add(ct, tuple(sz[k] * co[k] / 2 for k in range(3)))))
            for co in itertools.product([-1, 1], repeat=3)
        ]
        result["office"].append(
            {
                "id": g,
                "name": name,
                "ancestry": level.ancestry(g),
                "trigger": d.m_IsTrigger,
                "enabled": d.m_Enabled,
                "bounds": [[min(p[k] for p in points), max(p[k] for p in points)] for k in range(3)],
            }
        )
    if any(x in name.lower() for x in ["wander", "waypoint", "aitarget"]):
        result["wander"].append(
            {
                "id": g,
                "name": name,
                "gold": level.to_gold(level.position(g)),
                "ancestry": level.ancestry(g),
            }
        )
(level.out / "npc-parameters.json").write_text(json.dumps(result, indent=2), encoding="utf8")
print([(r["name"], r["gold"], r.get("NavMeshAgent", {})) for r in result["npcs"]])
print("office", len(result["office"]), "wander", len(result["wander"]))
