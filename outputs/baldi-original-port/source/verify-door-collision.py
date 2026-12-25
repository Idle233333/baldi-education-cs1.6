#!/usr/bin/env python3
"""离线检查 BSP v30 的门和出口。

关门时查门板自己的玩家碰撞，开门时单查世界。门板消失了还过不去，
就得看看门框后面是不是藏着一堵墙。
"""

import argparse
import json
import pathlib
import re
import struct

parser = argparse.ArgumentParser()
parser.add_argument("--map-dir", default="work/original-map")
args = parser.parse_args()
root = pathlib.Path(args.map_dir)
b = (root / "baldi_original.bsp").read_bytes()
assert struct.unpack_from("<i", b)[0] == 30
lumps = [struct.unpack_from("<ii", b, 4 + 8 * i) for i in range(15)]
planes = [struct.unpack_from("<4fi", b, i) for i in range(lumps[1][0], sum(lumps[1]), 20)]
clips = [struct.unpack_from("<iHH", b, i) for i in range(lumps[9][0], sum(lumps[9]), 8)]
heads = [struct.unpack_from("<4i", b, i + 36) for i in range(lumps[14][0], sum(lumps[14]), 64)]
entity_text = b[lumps[0][0] : sum(lumps[0])].decode("ascii")
entities = [
    dict(re.findall(r'"([^"\n]+)"\s+"([^"\n]*)"', s)) for s in re.findall(r"\{([^{}]*)\}", entity_text)
]
named = {e.get("targetname"): e for e in entities if e.get("targetname")}


def clip_child(n):
    return n - 65536 if n >= 65520 else n


def hull_content(p, model_id=0):
    n = heads[model_id][1]
    seen = 0
    while n >= 0:
        seen += 1
        assert seen <= len(clips) + 1
        plane_id, front, back = clips[n]
        plane = planes[plane_id]
        n = clip_child(front if sum(p[k] * plane[k] for k in range(3)) >= plane[3] else back)
    return n


def sample_line(a, b, model_id=0):
    # 线段跨过分割平面时，两半都能通过才算过关。
    def walk(a, b, n):
        if n < 0:
            return n != -2
        plane_id, front, back = clips[n]
        front = clip_child(front)
        back = clip_child(back)
        plane = planes[plane_id]
        da = sum(a[k] * plane[k] for k in range(3)) - plane[3]
        db = sum(b[k] * plane[k] for k in range(3)) - plane[3]
        if da >= 0 and db >= 0:
            return walk(a, b, front)
        if da < 0 and db < 0:
            return walk(a, b, back)
        t = da / (da - db)
        mid = [a[k] + t * (b[k] - a[k]) for k in range(3)]
        return walk(a, mid, front if da >= 0 else back) and walk(mid, b, front if db >= 0 else back)

    return walk(a, b, heads[model_id][1])


def entity_model(e):
    return int(e["model"][1:])


scene = json.loads((root / "door-scene.json").read_text("utf8"))
out = {
    "bsp_version": 30,
    "doors": [],
    "entrances": [],
    "errors": [],
    "world_planes": len(planes),
    "clipnodes": len(clips),
    "models": len(heads),
}
for door in scene["doors"]:
    name = door["targetname"]
    body = named.get(name)
    art = named.get(name + "_open")
    point = [*door["center"]]
    point[2] = 37.0
    axis = door["normal_axis"]
    a = point.copy()
    z = point.copy()
    a[axis] -= 32
    z[axis] += 32
    probe = {
        "targetname": name,
        "swinging": door["swinging"],
        "closed_model_content": hull_content(point, entity_model(body)) if body else None,
        "open_world_clear": sample_line(a, z),
        "source_mesh_objects": door["source_mesh_objects"],
        "center_body": point,
        "base_class": body.get("classname") if body else None,
        "open_class": art.get("classname") if art else None,
    }
    if not (
        body
        and art
        and probe["base_class"] == "func_wall"
        and probe["open_class"] == "func_illusionary"
        and probe["closed_model_content"] == -2
        and probe["open_world_clear"]
    ):
        out["errors"].append(probe)
    if door["swinging"] and not named.get(name + "_locked"):
        out["errors"].append({"missing_locked": name})
    out["doors"].append(probe)
for door in scene["entrances"]:
    name = "original_entrance_" + str(door["source"])
    body = named.get(name)
    point = [sum(x) / 2 for x in door["bounds"]]
    point[2] = 37.0
    # 出口挡板下移 128 单位。反过来在原模型里把采样点抬高同样的距离。
    lowered = point.copy()
    lowered[2] += 128
    probe = {
        "targetname": name,
        "raised_content": hull_content(point, entity_model(body)) if body else None,
        "lowered_content": hull_content(lowered, entity_model(body)) if body else None,
        "map_class": named.get(name + "_map", {}).get("classname"),
    }
    if not (
        body
        and probe["raised_content"] != -2
        and probe["lowered_content"] == -2
        and probe["map_class"] == "func_illusionary"
    ):
        out["errors"].append(probe)
    out["entrances"].append(probe)
out["all_valid"] = not out["errors"]
(root / "door-collision-validation.json").write_text(json.dumps(out, indent=2), encoding="utf8")
print(
    json.dumps(
        {
            "all_valid": out["all_valid"],
            "doors": len(out["doors"]),
            "entrances": len(out["entrances"]),
            "errors": out["errors"],
        },
        indent=2,
    )
)
raise SystemExit(0 if out["all_valid"] else 1)
