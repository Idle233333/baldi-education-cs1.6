#!/usr/bin/env python3
"""把 Classic 的 level2 转成 GoldSrc 的地图、材质和寻路点。

python convert-scene.py --data BALDI_Data --out output --libs python-libs
依赖 UnityPy 和 Pillow。
"""

import collections
import json
import math
import pathlib

from furniture_hulls import export_colliders
from locker_solids import close_lockers
from level_geometry import (
    asset_key,
    complete_masked_backfaces,
    entity,
    fmt,
    length,
    load_school,
    merge_brush_twins,
    pawn_vec,
    sky_box,
    sub,
    write_wad,
)


def floor_graph(floor_nodes, structural_faces, source_records, scale):
    # 先连相邻的地砖，隔墙的那一对直接跳过。
    nodes = sorted({tuple(p) for p in floor_nodes})
    edges = []

    def wall_blocks(a, b):
        for wall in structural_faces:
            box = wall["bbox"]
            n = wall["n"]
            ax = max(range(2), key=lambda k: abs(n[k]))
            if abs(n[ax]) < 0.95 or box[2][1] < 37 or box[2][0] > 37:
                continue
            d = box[ax][0]
            delta = b[ax] - a[ax]
            if abs(delta) < 1e-8:
                continue
            t = (d - a[ax]) / delta
            if t <= 0.0001 or t >= 0.9999:
                continue
            other = 1 - ax
            p = a[other] + t * (b[other] - a[other])
            if box[other][0] - 0.02 <= p <= box[other][1] + 0.02:
                return True
        return False

    for i, a in enumerate(nodes):
        for j in range(i + 1, len(nodes)):
            b = nodes[j]
            dx = abs(a[0] - b[0])
            dy = abs(a[1] - b[1])
            if (
                (abs(dx - 10 * scale) < 0.1 and dy < 0.1) or (abs(dy - 10 * scale) < 0.1 and dx < 0.1)
            ) and not wall_blocks(a, b):
                edges.append([i, j])

    # 内外门板共用一个门洞，取 _DoorIn 的中心就够了。
    # 门两侧各补一个点，绕开旁边那半截墙。
    door_boxes = []
    for r in source_records:
        if r["name"] != "_DoorIn":
            continue
        box = r["bounds"]
        axis = min(range(2), key=lambda k: box[k][1] - box[k][0])
        center = tuple((b[0] + b[1]) / 2 for b in box[:2]) + (37.0,)
        door_boxes.append((axis, center))
    base_count = len(nodes)
    for axis, center in door_boxes:
        ids = []
        for sign in [-1, 1]:
            pt = list(center)
            pt[axis] += sign * 2.5 * scale
            pt = tuple(round(x, 3) for x in pt)
            idx = len(nodes)
            nodes.append(pt)
            ids.append(idx)
            candidates = []
            for j in range(base_count):
                n = nodes[j]
                d = length(sub(pt, n))
                if d <= 8 * scale and (n[axis] - center[axis]) * sign > 0 and not wall_blocks(pt, n):
                    candidates.append((d, j))
            for d, j in sorted(candidates)[:2]:
                edges.append([idx, j])
        edges.append(ids)
    # 记下每片连通区域的大小。哪间教室成了孤岛，查表比满学校跑快。
    neighbors = [[] for _ in nodes]
    for a, b in edges:
        neighbors[a].append(b)
        neighbors[b].append(a)
    seen = set()
    nav_components = []
    for i in range(len(nodes)):
        if i in seen:
            continue
        stack = [i]
        seen.add(i)
        group = []
        while stack:
            n = stack.pop()
            group.append(n)
            for j in neighbors[n]:
                if j not in seen:
                    seen.add(j)
                    stack.append(j)
        nav_components.append(group)

    return nodes, edges, nav_components


level = load_school()
from PIL import Image
from unity_gameplay import field_pointer, read_scripts

source_records = []
# 一扇门有内外两面。按脚本里的引用配对，靠名字猜很容易认错门。
GAMEPLAY_REFERENCE = pathlib.Path(__file__).parent / "reference/baldi-classic-1.4.3-decompiled"
gameplay_scripts, gameplay_errors = read_scripts(
    level.scene, GAMEPLAY_REFERENCE, {"DoorScript", "SwingingDoorScript", "EntranceScript"}
)
if gameplay_errors:
    raise ValueError(gameplay_errors)
door_renderer_data = {}
entrance_renderer_data = {}
for record in gameplay_scripts:
    fields = record["fields"]
    if record["script"] in ["DoorScript", "SwingingDoorScript"]:
        for side in ["inside", "outside"]:
            door_renderer_data[fields[side]["game_object"]] = record
    elif record["script"] == "EntranceScript":
        entrance_renderer_data[fields["wall"]["game_object"]] = record

world_brushes = []
detail_brushes = []
detail_groups = {}
DETAIL_CELL_SIZE = 256.0
door_brushes = collections.defaultdict(list)
door_info = {}
door_variants = collections.defaultdict(lambda: collections.defaultdict(list))
entrance_brushes = collections.defaultdict(list)
entrance_variants = collections.defaultdict(list)
entrance_info = {}
floor_nodes = []
bounds = []
structural_faces = []
masked_brushes = collections.defaultdict(list)
masked_info = {}
# 先记下没加厚的墙面和门洞，再做接缝。
# 要是拿加厚后的坐标反推，边界会往外多跑半个墙厚。
for g, cs in level.components.items():
    if (
        "MeshRenderer" not in cs
        or "MeshFilter" not in cs
        or not level.active(g)
        or not cs["MeshRenderer"][1].m_Enabled
    ):
        continue
    is_wall = level.objects[g].m_Name.split(" (")[0] in ["Wall", "_Side"]
    is_door = g in door_renderer_data
    if not is_wall and not is_door:
        continue
    mesh, h, triangles, verts, normals, start, count = level.renderer_geometry(
        g, cs["MeshRenderer"][1], cs["MeshFilter"][1]
    )
    for ts in triangles[start : start + count]:
        ids = {i for tri in ts for i in tri}
        box = [[min(verts[i][k] for i in ids), max(verts[i][k] for i in ids)] for k in range(3)]
        if is_door:
            level.door_openings.append(box)
        if is_wall:
            ax = min(range(2), key=lambda k: box[k][1] - box[k][0])
            if box[ax][1] - box[ax][0] < 0.01:
                level.wall_panels.append({"source_object": g, "normal_axis": ax, "bounds": box})

for gi, (g, cs) in enumerate(level.components.items()):
    if "MeshRenderer" not in cs or "MeshFilter" not in cs or not level.active(g):
        continue
    rr, renderer = cs["MeshRenderer"]
    mf = cs["MeshFilter"][1]
    if not renderer.m_Enabled:
        continue
    name = level.objects[g].m_Name
    try:
        mesh, h, triangles, verts, normals, start, count = level.renderer_geometry(g, renderer, mf)
        uvs = h.m_UV0
        if not uvs or not normals:
            raise ValueError("Original mesh has no UV/normal data")
        made = 0
        all_ids = set()
        materials = []
        classifications = set()
        object_detail_brushes = []
        is_door = g in door_renderer_data
        is_entrance = g in entrance_renderer_data
        structural = name.split(" (")[0] in ["Wall", "Floor", "Ceiling", "Grass", "Fence", "_Side"]
        is_wall = name.split(" (")[0] in ["Wall", "_Side"]
        for j in range(count):
            ti = start + j
            ts = triangles[ti]
            ids = {i for t in ts for i in t}
            all_ids.update(ids)
            mat = level.material(renderer.m_Materials[min(j, len(renderer.m_Materials) - 1)])
            if mat is None:
                raise ValueError("Original material missing _MainTex; preserved in omitted report")
            if is_door:
                mat = level.material(
                    field_pointer(level.scene, door_renderer_data[g]["fields"]["closed"])
                )
            is_masked = (
                structural and mat["texture"]["name"].startswith("{") and not is_door and not is_entrance
            )
            materials.append(mat["material"])
            bs = level.mesh_brushes(
                verts,
                normals,
                uvs,
                ts,
                mat,
                2.0 if structural or is_door else 0.5,
                source=g if is_wall and not is_door and not is_entrance else None,
            )
            if is_door:
                classifications.add("door")
                parent = level.transforms[level.transform_ids[g]].m_Father.m_PathID
                door_brushes[parent].extend(bs)
                record = door_renderer_data[g]
                door_info[parent] = {
                    "source": parent,
                    "name": level.objects[level.transforms[parent].m_GameObject.m_PathID].m_Name,
                    "script": record,
                    "targetname": "original_door_" + str(parent),
                    "swinging": record["script"] == "SwingingDoorScript",
                }
                for state in ["open", "locked"]:
                    if state not in record["fields"]:
                        continue
                    state_mat = level.material(field_pointer(level.scene, record["fields"][state]))
                    door_variants[parent][state].extend(
                        level.mesh_brushes(verts, normals, uvs, ts, state_mat, 2.0)
                    )
            elif is_entrance:
                classifications.add("entrance")
                record = entrance_renderer_data[g]
                eid = record["game_object"]
                entrance_brushes[eid].extend(bs)
                entrance_info[eid] = {
                    "source": eid,
                    "wall_game_object": g,
                    "targetname": "original_entrance_" + str(eid),
                    "script": record,
                    "raised_origin": [0, 0, 0],
                    "lowered_origin": [0, 0, -10 * level.scale],
                }
                state_mat = level.material(field_pointer(level.scene, record["fields"]["map"]))
                entrance_variants[eid].extend(
                    level.mesh_brushes(verts, normals, uvs, ts, state_mat, 2.0)
                )
            elif is_masked:
                kind = "window" if "window" in mat["material"].lower() else "masked"
                classifications.add(kind)
                box = [[min(verts[i][k] for i in ids), max(verts[i][k] for i in ids)] for k in range(3)]
                mask_key = tuple(round(a, 2) for pair in box for a in pair)
                masked_brushes[mask_key].extend(bs)
                info = masked_info.setdefault(
                    mask_key,
                    {
                        "kind": kind,
                        "source_mesh_objects": [],
                        "materials": [],
                        "bounds": box,
                        "textures": [],
                    },
                )
                info["source_mesh_objects"].append(g)
                info["materials"].append(mat["material"])
                info["textures"].append(mat["texture"]["name"])
            elif structural:
                classifications.add("world")
                world_brushes.extend(bs)
            else:
                classifications.add("detail")
                detail_brushes.extend(bs)
                object_detail_brushes.extend(bs)
            made += len(bs)
            if structural and name.startswith("Wall"):
                for t in ts[:1]:
                    structural_faces.append(
                        {
                            "n": normals[t[0]],
                            "bbox": [
                                [min(verts[i][k] for i in ids), max(verts[i][k] for i in ids)]
                                for k in range(3)
                            ],
                        }
                    )
        points = [verts[i] for i in all_ids]
        bounds.extend(points)
        bbox = [[min(p[k] for p in points), max(p[k] for p in points)] for k in range(3)]
        # 按 256 单位的网格收拢整件家具。别让每根椅子腿都切一次世界，
        # 不然光是一间教室，就能给 VIS 添一大堆要算的分区。
        if object_detail_brushes:
            cell = tuple(math.floor(sum(bbox[k]) / 2 / DETAIL_CELL_SIZE) for k in range(2))
            group = detail_groups.setdefault(
                cell,
                {
                    "targetname": "original_static_detail_%d_%d" % cell,
                    "classname": "func_wall",
                    "cell": cell,
                    "cell_size": DETAIL_CELL_SIZE,
                    "source_mesh_objects": [],
                    "source_names": [],
                    "bounds": [[a, b] for a, b in bbox],
                    "brushes_data": [],
                },
            )
            group["source_mesh_objects"].append(g)
            group["source_names"].append(name)
            group["brushes_data"].extend(object_detail_brushes)
            for k in range(3):
                group["bounds"][k] = [
                    min(group["bounds"][k][0], bbox[k][0]),
                    max(group["bounds"][k][1], bbox[k][1]),
                ]
        source_records.append(
            {
                "game_object": g,
                "name": name,
                "entity_classification": next(iter(classifications))
                if len(classifications) == 1
                else "mixed",
                "mesh": asset_key(mf.m_Mesh),
                "batch_start": start,
                "batch_count": count,
                "materials": materials,
                "bounds": bbox,
                "brushes": made,
            }
        )
        if name == "Floor" and abs(bbox[2][0]) < 0.1 and abs(bbox[2][1]) < 0.1:
            floor_nodes.append([round((b[0] + b[1]) / 2, 3) for b in bbox[:2]] + [37.0])
    except Exception as ex:
        level.omitted.append({"object": g, "name": name, "error": str(ex)})
    if gi % 500 == 0:
        print("Scene objects", gi, "brushes", len(world_brushes) + len(detail_brushes), flush=True)


landmarks, sprite_records = level.landmarks()
static_entities = level.decorations(sprite_records)
nodes, edges, nav_components = floor_graph(floor_nodes, structural_faces, source_records, level.scale)
# WAD3 里放一张叫 sky 的占位纹理，编译器看名字认天空。
# 抬头看到的六个面来自 gfx/env/baldi_original*.tga，
# 由 export-original-sky.py 从原场景的天空盒导出。
level.textures["sky"] = {
    "name": "sky",
    "image": Image.new("RGBA", (16, 16), (0, 0, 0, 255)),
    "key": ("compiler_sky_surface",),
    "source_name": "GoldSrc sky compiler marker",
    "original_size": (16, 16),
    "size": (16, 16),
}

write_wad(level.out / "baldi_original.wad", level.textures.values())
world_brushes = merge_brush_twins(world_brushes)
for key, bs in masked_brushes.items():
    masked_brushes[key] = complete_masked_backfaces(merge_brush_twins(bs))
    info = masked_info[key]
    info["source_mesh_objects"] = sorted(set(info["source_mesh_objects"]))
    info["materials"] = list(dict.fromkeys(info["materials"]))
    info["textures"] = list(dict.fromkeys(info["textures"]))
    info["targetname"] = "original_" + info["kind"] + "_" + str(min(info["source_mesh_objects"]))
    info["brushes"] = len(masked_brushes[key])
    info["normal_axis"] = min(range(3), key=lambda a: info["bounds"][a][1] - info["bounds"][a][0])

# 窗户透了，围栏也透了，BSP 编译器却当成地图漏气。
# 在整所学校外面再包六块天空，既能封住世界，也不挡窗外的景。
source_bounds = [[min(p[k] for p in bounds), max(p[k] for p in bounds)] for k in range(3)]
sky_bounds = [
    [math.floor((a - 128) / 128) * 128, math.ceil((b + 128) / 128) * 128] for a, b in source_bounds
]
sky_thickness = 32
sky_brushes = []
for ax in range(3):
    for side in (0, 1):
        lo = [a - sky_thickness for a, b in sky_bounds]
        hi = [b + sky_thickness for a, b in sky_bounds]
        if side == 0:
            hi[ax] = sky_bounds[ax][0]
        else:
            lo[ax] = sky_bounds[ax][1]
        sky_brushes.append(sky_box(lo, hi))
world_brushes.extend(sky_brushes)
for k in door_brushes:
    door_brushes[k] = merge_brush_twins(door_brushes[k])
    for state in door_variants[k]:
        door_variants[k][state] = merge_brush_twins(door_variants[k][state])
    records = [
        r
        for r in source_records
        if r["game_object"]
        in [door_info[k]["script"]["fields"][side]["game_object"] for side in ["inside", "outside"]]
    ]
    box = [
        [min(r["bounds"][axis][0] for r in records), max(r["bounds"][axis][1] for r in records)]
        for axis in range(3)
    ]
    door_info[k].update(
        bounds=box,
        center=[sum(a) / 2 for a in box],
        normal_axis=min(range(2), key=lambda a: box[a][1] - box[a][0]),
        source_mesh_objects=[r["game_object"] for r in records],
    )
for k in entrance_info:
    entrance_info[k]["bounds"] = next(
        r["bounds"] for r in source_records if r["game_object"] == entrance_info[k]["wall_game_object"]
    )

entities = list(static_entities)
for cell, group in sorted(detail_groups.items()):
    # 只换这些面的归属，顶点和 UV 都还是世界坐标。
    # 再给实体加一次位移，整排桌子就得搬家。
    entities.append(
        entity({"classname": "func_wall", "targetname": group["targetname"]}, group["brushes_data"])
    )
for key, bs in masked_brushes.items():
    # 窗户挡人，视线可以穿过透明像素。
    # 两边都要透，内窗尤其容易漏掉背面。
    entities.append(
        entity(
            {
                "classname": "func_wall",
                "targetname": masked_info[key]["targetname"],
                "rendermode": "4",
                "renderamt": "255",
            },
            bs,
        )
    )
for did, bs in door_brushes.items():
    # 门框不动，按 DoorScript 和 SwingingDoorScript 切换门板的材质与碰撞。
    name = "original_door_" + str(did)
    entities.append(
        entity({"classname": "func_wall", "targetname": name, "rendermode": "4", "renderamt": "255"}, bs)
    )
    for state, variant in door_variants[did].items():
        entities.append(
            entity(
                {
                    "classname": "func_illusionary",
                    "targetname": name + "_" + state,
                    "rendermode": "4",
                    "renderamt": "0",
                    "skin": "-1",
                },
                variant,
            )
        )
for eid, bs in entrance_brushes.items():
    name = "original_entrance_" + str(eid)
    entities.append(entity({"classname": "func_wall", "targetname": name}, bs))
    entities.append(
        entity(
            {
                "classname": "func_illusionary",
                "targetname": name + "_map",
                "rendermode": "4",
                "renderamt": "0",
                "skin": "-1",
            },
            entrance_variants[eid],
        )
    )
(level.out / "door-scene.json").write_text(
    json.dumps(
        {
            "doors": list(door_info.values()),
            "entrances": list(entrance_info.values()),
            "original_fields_complete": not gameplay_errors,
        },
        indent=2,
    ),
    encoding="utf8",
)
door_ids = sorted(door_info)
inc = [
    "// Generated from original level2 MonoBehaviour and MeshRenderer data.",
    "#define ORIGINAL_DOOR_COUNT " + str(len(door_ids)),
    "new const g_originalDoorIds[ORIGINAL_DOOR_COUNT] = { "
    + ", ".join(str(i) for i in door_ids)
    + " };",
    "new const bool:g_originalDoorSwing[ORIGINAL_DOOR_COUNT] = { "
    + ", ".join("true" if door_info[i]["swinging"] else "false" for i in door_ids)
    + " };",
]
for label, key in [("Center", "center"), ("Mins", "bounds"), ("Maxs", "bounds")]:
    arrays = []
    for did in door_ids:
        rec = door_info[did]
        vals = rec[key] if key == "center" else [b[0 if label == "Mins" else 1] for b in rec[key]]
        arrays.append(pawn_vec(vals))
    inc.append(
        "new const Float:g_originalDoor"
        + label
        + "[ORIGINAL_DOOR_COUNT][3] = {\n    "
        + ",\n    ".join(arrays)
        + "\n};"
    )
(level.out / "baldi_door_scene.inc").write_text("\n".join(inc) + "\n", encoding="ascii")

spawn = next(x for x in landmarks if x["name"] == "Player")["gold"]
spawn = (spawn[0], spawn[1], 37.0)
entities.extend(
    [
        entity({"classname": "info_player_start", "origin": fmt(spawn), "angle": "90"}),
        entity(
            {
                "classname": "info_player_deathmatch",
                "origin": fmt((spawn[0], spawn[1] - 40, 37.0)),
                "angle": "90",
            }
        ),
    ]
)
(level.out / "baldi_original.map").write_text(
    entity(
        {
            "classname": "worldspawn",
            "mapversion": "220",
            "wad": str(level.out / "baldi_original.wad"),
            "message": "Baldi Classic original level2 geometry port",
            "skyname": "baldi_original",
        },
        world_brushes,
    )
    + "\n"
    + "\n".join(entities)
    + "\n",
    encoding="ascii",
)
manifest = {
    "source": "Original BALDI_Data/level2",
    "unity_version": level.scene.unity_version,
    "map": "baldi_original",
    "scale": level.scale,
    "offset_unity": level.offset,
    "mapping": "GoldSrc = scale * (Unity.x - 5, Unity.z - 165, Unity.y)",
    "spawn_body": spawn,
    "landmarks": landmarks,
    "sprites": sprite_records,
    "doors": list(door_info.values()),
    "entrances": list(entrance_info.values()),
    "nodes": nodes,
    "edges": edges,
    "nav_components": [len(c) for c in nav_components],
    "geometry": source_records,
    "omitted": level.omitted,
    "textures": [{k: v for k, v in tx.items() if k != "image"} for tx in level.textures.values()],
    "stats": {
        "world_brushes": len(world_brushes),
        "detail_brushes": len(detail_brushes),
        "doors": len(door_brushes),
        "door_brushes": sum(map(len, door_brushes.values())),
        "mesh_objects_converted": len(source_records),
        "textures": len(level.textures),
        "nav_nodes": len(nodes),
        "nav_edges": len(edges),
        "omitted": len(level.omitted),
        "static_sprite_entities": len(static_entities),
    },
    "conversion_notes": [
        "Unity zero-thickness planes receive BSP thickness; opposing vertical planes are merged into one thin brush with both original materials.",
        "Original static batches use recorded submesh range and baked world positions.",
        "Original doors retain their world geometry and closed/open/locked materials; a gameplay adapter toggles brush collision and material entities with original timings. Entrance walls are separate controlled brush entities.",
        "SpriteRenderer records are exported separately for the gameplay/decoration adapter.",
        "Original material colors and UV tiling are retained; textures quantized to WAD3 palette. Untextured original _Color values are rasterized without new art.",
        "Scale12.8 maps original camera world height5 to GoldSrc eye height64; native CS player hull72 differs from original CharacterController proportions.",
        "No replacement artwork or manually drawn room layout is used.",
    ],
}
manifest["static_detail_groups"] = [
    dict({k: v for k, v in group.items() if k != "brushes_data"}, brushes=len(group["brushes_data"]))
    for cell, group in sorted(detail_groups.items())
]
manifest["stats"]["static_detail_models"] = len(detail_groups)
manifest["conversion_notes"].append(
    "Original furniture brushes are grouped by 256-unit XY renderer-centroid cells into fixed solid func_wall submodels; every original plane and UV is unchanged. Navigation checks include these fixed submodel player hulls."
)
manifest.update(
    windows=[info for info in masked_info.values() if info["kind"] == "window"],
    masked_surfaces=[info for info in masked_info.values() if info["kind"] != "window"],
    wall_seams=level.wall_seams,
    sky_enclosure={
        "skyname": "baldi_original",
        "source_bounds": source_bounds,
        "inner_bounds": sky_bounds,
        "thickness": sky_thickness,
        "brushes": len(sky_brushes),
    },
)
manifest["stats"].update(
    windows=len(manifest["windows"]),
    masked_surfaces=len(manifest["masked_surfaces"]),
    sealed_wall_endpoints=len(level.wall_seams),
    sky_brushes=len(sky_brushes),
)
manifest["conversion_notes"].extend(
    [
        "Masked original windows and fences are solid func_wall models, allowing PVS through their transparent pixels. Reverse-facing originals are merged; only missing backfaces receive the same original texture.",
        "Only original perpendicular wall joins receive a half-thickness endpoint extension; original door openings are excluded. Thin wall end caps fold the original UV basis and retain the original material.",
        "An external sky compiler enclosure surrounds the recorded original bounds with a 128-unit margin; the displayed skybox comes from the original Unity skybox.",
    ]
)
(level.out / "scene-manifest.json").write_text(
    json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf8"
)
print(json.dumps(manifest["stats"], indent=2))
print("Omitted", level.omitted[:20])

# AMXX 读这里的点位。顺序和颜色得跟七本笔记一一对应。
nav = ["# Original Baldi Classic level2; scale " + str(level.scale), "spawn " + fmt(spawn) + " 90"]
baldi = next(r for r in sprite_records if r["name"] == "BaldiSprite")
bp = baldi["gold"]
bs = baldi["world_height"] / baldi["image_size"][1]
nav += ["baldi " + fmt((bp[0], bp[1], 37)), "baldi_art " + ("%.9g" % bs) + " " + ("%.9g" % (bp[2] - 37))]
bookcolors = ["Black", "Green", "Cyan", "Red", "Yellow", "Salmon", "Blue"]
for i, color in enumerate(bookcolors):
    r = next(r for r in sprite_records if r["sprite_name"] == "_nb" + color)
    nav.append(
        "book "
        + str(i)
        + " "
        + fmt(r["gold"])
        + " "
        + color.lower()
        + " "
        + ("%.9g" % (r["world_height"] / r["image_size"][1]))
    )
for i, r in enumerate(r for r in landmarks if r["name"] == "ExitTrigger"):
    nav.append("exit " + str(i) + " " + fmt((r["gold"][0], r["gold"][1], 37)))
for i, n in enumerate(nodes):
    nav.append("node " + str(i) + " " + fmt(n))
for a, b in edges:
    nav.append("edge %d %d" % (a, b))
(level.out / "baldi_original.bnav").write_text("\n".join(nav) + "\n", encoding="ascii")

close_lockers(level.out)
export_colliders(level, source_records)
