#!/usr/bin/env python3
"""导出人、道具和触发器。这里不生成 BSP，也不动校舍几何。"""

import collections
import itertools
import json
import pathlib

from level_geometry import (
    IDENTITY,
    add,
    length,
    load_school,
    local_matrix,
    matmul,
    transform_direction,
    transform_point,
    xyz,
)

level = load_school()
from unity_gameplay import field_pointer, parse_script, read_scripts

reference = pathlib.Path(__file__).parent / "reference/baldi-classic-1.4.3-decompiled"
selected = {
    "DoorScript",
    "SwingingDoorScript",
    "EntranceScript",
    "NearExitTriggerScript",
    "ExitTriggerScript",
    "CraftersTriggerScript",
    "FacultyTriggerScript",
    "PickupScript",
    "TapePlayerScript",
    "QuarterSpawnScript",
    "NeedMoreScript",
    "GameControllerScript",
    "BaldiScript",
    "MathGameScript",
    "NotebookScript",
    "BullyScript",
    "CraftersScript",
    "BsodaSparyScript",
    "AlarmClockScript",
    "FirstPrizeScript",
    "PlaytimeScript",
    "PrincipalScript",
    "SweepScript",
    "BsodaEffectScript",
}
scripts, errors = read_scripts(level.scene, reference, selected)
manifest = json.loads((level.out / "scene-manifest.json").read_text("utf8"))
script_objects = {r["game_object"] for r in scripts}
objects = []
for r in level.scene.objects.values():
    if r.type.name in ["SphereCollider", "CapsuleCollider", "NavMeshAgent"]:
        d = r.parse_as_object()
        level.components[d.m_GameObject.m_PathID][r.type.name] = (r, d)


def descendant(child, parent):
    while child:
        if child == parent:
            return True
        tid = level.transform_ids.get(child)
        t = level.transforms.get(tid)
        child = (
            level.transforms[t.m_Father.m_PathID].m_GameObject.m_PathID
            if t and t.m_Father.m_PathID
            else 0
        )
    return False


def box_corners(kind, data):
    center = xyz(data.m_Center)
    if kind == "BoxCollider":
        size = xyz(data.m_Size)
    else:
        size = [data.m_Radius * 2] * 3
        if kind == "CapsuleCollider":
            size[data.m_Direction] = max(data.m_Height, 2 * data.m_Radius)
    for signs in itertools.product([-1, 1], repeat=3):
        yield add(center, tuple(size[k] * signs[k] / 2 for k in range(3)))


def collider(object_id, kind):
    reader, data = level.components[object_id][kind]
    record = {"type": kind, "data": reader.parse_as_dict()}
    matrix = level.world_matrix(level.transform_ids[object_id])
    if kind == "MeshCollider":
        if not data.m_Mesh.m_PathID:
            return record
        _, mesh, _ = level.mesh(data.m_Mesh)
        local_points = mesh.m_Vertices
    else:
        local_points = box_corners(kind, data)
    points = [level.to_gold(transform_point(matrix, point)) for point in local_points]
    if points:
        record["gold_bounds"] = [
            [min(p[k] for p in points), max(p[k] for p in points)] for k in range(3)
        ]
    return record


actors = {
    "Baldi",
    "Principal of the Thing",
    "Playtime",
    "Gotta Sweep",
    "1st Prize",
    "Its a Bully",
    "Arts and Crafters",
}
prop_names = (
    "tutor",
    "pickup",
    "bsodamachine",
    "zestymachine",
    "payphone",
    "tapeplayer",
    "crafters",
    "bully",
    "entrance",
    "exittrigger",
    "facultytrigger",
)

for g, go in level.objects.items():
    if g not in level.transform_ids:
        continue
    name = go.m_Name
    parents = level.ancestry(g)
    # 有的触发器自己没脚本，得靠父对象或者物件名把它找回来。
    if (
        g not in script_objects
        and actors.isdisjoint(parents)
        and not any(word in name.lower() for word in prop_names)
    ):
        continue
    rec = {
        "id": g,
        "name": name,
        "unity": level.position(g),
        "gold": level.to_gold(level.position(g)),
        "active": level.active(g),
        "self_active": bool(go.m_IsActive),
        "ancestry": parents,
        "transform": level.world_matrix(level.transform_ids[g]),
        "sprites": [r for r in manifest["sprites"] if descendant(r["id"], g)],
    }
    rec["scripts"] = [r for r in scripts if r["game_object"] == g]
    rec["colliders"] = [collider(g, t) for t in level.components[g] if t.endswith("Collider")]
    objects.append(rec)

# 袜子冲向哪里、从哪儿溜走，都藏在脚本引用的 Transform 里。
refs = {}
for script in scripts:
    for field in script["fields"].values():
        if not isinstance(field, dict) or not field.get("path") or field.get("file") != 0:
            continue
        rid = field["path"]
        g = field.get("game_object")
        if g in level.transform_ids:
            refs[str(rid)] = {
                "object_id": rid,
                "game_object": g,
                "name": level.objects[g].m_Name,
                "gold": level.to_gold(level.position(g)),
                "unity": level.position(g),
                "active": level.active(g),
            }

# 喷雾和闹钟用预制体自己的原点。套用学校偏移，汽水一开就喷隔壁去了。
prefabs = []


def prefab_export(pointer, parent=IDENTITY):
    reader = pointer.deref()
    go = reader.parse_as_object()
    parts = []
    for c in go.m_Component:
        ptr = getattr(c, "component", None)
        if ptr is None:
            ptr = c[1] if isinstance(c, tuple) else c
        cr = ptr.deref()
        parts.append((cr, cr.parse_as_object(check_read=False)))
    t = next(d for r, d in parts if r.type.name == "Transform")
    wm = matmul(parent, local_matrix(t))
    rec = {
        "id": reader.path_id,
        "asset": str(reader.assets_file.name),
        "name": go.m_Name,
        "active": bool(go.m_IsActive),
        "local_transform": wm,
        "local_gold_origin": [wm[0][3] * level.scale, wm[2][3] * level.scale, wm[1][3] * level.scale],
        "components": [],
        "children": [],
    }

    def local_point(point):
        x, y, z = transform_point(wm, point)
        return (x * level.scale, z * level.scale, y * level.scale)

    for cr, d in parts:
        typ = cr.type.name
        if typ == "Transform":
            continue
        component = {"type": typ}
        if typ == "MonoBehaviour":
            component["script"] = parse_script(cr, reference)
        elif typ in ["BoxCollider", "SphereCollider", "CapsuleCollider"]:
            component["data"] = cr.parse_as_dict()
            points = [local_point(p) for p in box_corners(typ, d)]
            component["local_gold_bounds"] = [
                [min(p[k] for p in points), max(p[k] for p in points)] for k in range(3)
            ]
        elif typ == "SpriteRenderer" and d.m_Sprite.m_PathID:
            sp = d.m_Sprite.deref_parse_as_object()
            width = sp.m_Rect.width / sp.m_PixelsToUnits
            hei = sp.m_Rect.height / sp.m_PixelsToUnits
            center = ((0.5 - sp.m_Pivot.x) * width, (0.5 - sp.m_Pivot.y) * hei, 0)
            component.update(
                sprite_name=sp.m_Name,
                image_size=sp.image.size,
                pivot=[sp.m_Pivot.x, sp.m_Pivot.y],
                local_gold_center=local_point(center),
                world_width=length(transform_direction(wm, (width, 0, 0))) * level.scale,
                world_height=length(transform_direction(wm, (0, hei, 0))) * level.scale,
            )
        else:
            component["data"] = cr.parse_as_dict(check_read=False)
        rec["components"].append(component)
    for child in t.m_Children:
        tr = child.deref_parse_as_object()
        rec["children"].append(prefab_export(tr.m_GameObject, wm))
    return rec


gc = next(r for r in scripts if r["script"] == "GameControllerScript")
for field in ["bsodaSpray", "alarmClock"]:
    prefabs.append(
        {"field": field, "root": prefab_export(field_pointer(level.scene, gc["fields"][field]))}
    )
animations = []
for reader in level.env.objects:
    if reader.type.name != "AnimationClip":
        continue
    clip = reader.parse_as_object()
    if not any(w in clip.m_Name.lower() for w in ["jump", "playtime", "disappoint"]):
        continue
    frames = []
    for curve in getattr(clip, "m_PPtrCurves", []):
        for key in curve.curve:
            try:
                frames.append({"time": key.time, "sprite": key.value.deref_parse_as_object().m_Name})
            except Exception:
                pass
    mapping = []
    for ptr in getattr(getattr(clip, "m_ClipBindingConstant", None), "pptrCurveMapping", []):
        try:
            mapping.append(ptr.deref_parse_as_object().m_Name)
        except Exception:
            mapping.append(None)
    muscle = getattr(clip, "m_MuscleClip", None)
    animations.append(
        {
            "name": clip.m_Name,
            "frames": frames,
            "binding_sprites": mapping,
            "sample_rate": clip.m_SampleRate,
            "start_time": getattr(muscle, "m_StartTime", None),
            "stop_time": getattr(muscle, "m_StopTime", None),
            "loop_time": getattr(muscle, "m_LoopTime", None),
            "wrap_mode": clip.m_WrapMode,
            "compiled_clip": reader.parse_as_dict().get("m_MuscleClip", {}).get("m_Clip", {}),
        }
    )

result = {
    "prefabs": prefabs,
    "animations": animations,
    "source": "Original BALDI_Data/level2 serialized objects",
    "scale": level.scale,
    "mapping": "GoldSrc = scale*(x-5,z-165,y)",
    "objects": objects,
    "scripts": scripts,
    "references": refs,
    "parse_errors": errors,
}
(level.out / "gameplay-scene.json").write_text(json.dumps(result, indent=2), encoding="utf8")
print(
    json.dumps(
        {
            "objects": len(objects),
            "scripts": len(scripts),
            "errors": errors,
            "types": dict(collections.Counter(r["script"] for r in scripts)),
        },
        indent=2,
    )
)
