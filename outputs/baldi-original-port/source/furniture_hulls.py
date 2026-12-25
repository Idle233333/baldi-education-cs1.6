"""按原场景的 BoxCollider 给桌椅做碰撞。

引擎会按玩家的身材把障碍物往外扩。沿 X、Y 分带切开，椅子腿就不用
互相挤出一堆小碰撞面。可见模型、光照贴图和点射线都走原来的数据。
"""

import itertools
import json
import math
import pathlib
import re
import struct
import sys


def export_colliders(level, records):
    from level_geometry import transform_point, xyz

    result = []
    for record in records:
        if record["entity_classification"] != "detail" or "Locker" in record["name"]:
            continue

        # 有的模型拆了好几块，但碰撞只挂在父物件上。
        owner = record["game_object"]
        while owner and "BoxCollider" not in level.components[owner]:
            parent = level.transforms[level.transform_ids[owner]].m_Father.m_PathID
            owner = level.transforms[parent].m_GameObject.m_PathID if parent else 0
        if not owner:
            continue
        box = level.components[owner]["BoxCollider"][1]
        if not box.m_Enabled or box.m_IsTrigger:
            continue

        center = xyz(box.m_Center)
        size = xyz(box.m_Size)
        matrix = level.world_matrix(level.transform_ids[owner])
        corners = []
        for signs in itertools.product([-1, 1], repeat=3):
            point = tuple(center[i] + 0.5 * size[i] * signs[i] for i in range(3))
            corners.append(level.to_gold(transform_point(matrix, point)))
        result.append(
            dict(
                source=record["game_object"],
                collider=owner,
                points=corners,
                cls=level.objects[owner].m_Name,
            )
        )

    (level.out / "furniture-colliders.json").write_text(json.dumps(result, indent=2), encoding="utf8")


def footprint(corners, half, height):
    # 有把椅子翻了，原碰撞盒斜着伸到过道里。投影时把它收回模型边界。
    xy = sorted(
        set(
            (round(x + dx, 3), round(y + dy, 3))
            for x, y, z in corners
            for dx, dy in itertools.product((-half, half), repeat=2)
        )
    )

    def edge(points):
        out = []
        for p in points:
            while len(out) > 1:
                a, b = out[-2:]
                if (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]) > 0.002:
                    break
                out.pop()
            out.append(p)
        return out[:-1]

    poly = edge(xy) + edge(reversed(xy))
    x, y = zip(*poly)
    z = [v[2] for v in corners]
    bounds = ((min(x), max(x)), (min(y), max(y)), (min(z) - height, max(z) + height))
    sides = []
    for a, b in zip(poly, poly[1:] + poly[:1]):
        dx = b[0] - a[0]
        dy = b[1] - a[1]
        length = math.hypot(dx, dy)
        if min(abs(dx), abs(dy)) < 0.002:
            continue
        nx, ny = dy / length, -dx / length
        sides.append((nx, ny, 0.0, nx * a[0] + ny * a[1], 3 if abs(nx) > abs(ny) else 4))
    return bounds, sides


def apply(root):
    src = root / "baldi_original.bsp"
    raw = src.read_bytes()
    assert struct.unpack_from("<i", raw)[0] == 30
    lumps = [bytearray(raw[o : o + n]) for o, n in struct.iter_unpack("<ii", raw[4:124])]
    manifest = json.loads((root / "scene-manifest.json").read_text("utf8"))
    colliders = {
        item["source"]: item
        for item in json.loads((root / "furniture-colliders.json").read_text("utf8"))
    }
    geometry = {r["game_object"]: r for r in manifest["geometry"]}
    entities = [
        dict(re.findall(r'"([^"\n]+)"\s+"([^"\n]*)"', s))
        for s in re.findall(r"\{([^{}]*)\}", lumps[0].decode("ascii"))
    ]
    models = {
        r["targetname"]: int(r["model"][1:])
        for r in entities
        if r.get("targetname", "").startswith("original_static_detail_")
    }
    planes = {p: i for i, p in enumerate(struct.iter_unpack("<4fi", lumps[1]))}

    def add_clip_node(plane, plus, minus):
        if plus == minus:
            return plus
        if plane not in planes:
            planes[plane] = len(lumps[1]) // 20
            lumps[1].extend(struct.pack("<4fi", *plane))
        index = len(lumps[9]) // 8
        lumps[9].extend(struct.pack("<ihh", planes[plane], plus, minus))
        return index

    def axis(k, value):
        return (int(k == 0), int(k == 1), int(k == 2), value, k)

    def build(boxes, k=0):
        if not boxes:
            return -1
        if k == 3:
            outside = -1
            for _, sides in boxes:
                inside = -2
                for plane in sides:
                    inside = add_clip_node(plane, outside, inside)
                outside = inside
            return outside
        cuts = sorted(set(v for bounds, _ in boxes for v in bounds[k]))

        def split(lo, hi):
            if hi - lo == 1:
                if lo == 0 or lo == len(cuts):
                    return -1
                return build(
                    [b for b in boxes if b[0][k][0] <= cuts[lo - 1] and cuts[lo] <= b[0][k][1]], k + 1
                )
            mid = (lo + hi) // 2
            return add_clip_node(axis(k, cuts[mid - 1]), split(mid, hi), split(lo, mid))

        return split(0, len(cuts) + 1)

    result = {"groups": {}, "colliders": 0, "clipnodes_before": len(lumps[9]) // 8}
    for group in manifest["static_detail_groups"]:
        ids = group["source_mesh_objects"]
        if not all(
            geometry[i]["name"]
            in ["CombinedMeshes_StudentDesk", "CombinedMeshes_Desk", "CombinedMeshes_Chair", "Seat"]
            for i in ids
        ):
            continue
        name = group["targetname"]
        m = models[name]
        corners = []
        for obj in ids:
            points = colliders[obj]["points"]
            bounds = geometry[obj]["bounds"]
            # 有些盒子埋进地板足足 19 单位，碰撞别跟着钻到子模型外面去。
            points = [[max(b[0], min(b[1], u)) for u, b in zip(p, bounds)] for p in points]
            corners.append(points)
        result["colliders"] += len(ids)
        result["groups"][name] = ids
        for hull, height in [(1, 36), (3, 18)]:
            boxes = [footprint(p, 16, height) for p in corners]
            n = build(boxes)
            struct.pack_into("<i", lumps[14], 64 * m + 36 + 4 * hull, n)
    # 丢掉已经用不上的节点。旧树里的共享分支只复制一次，别把地图越抄越胖。
    nodes = list(struct.iter_unpack("<ihh", lumps[9]))
    new = bytearray()
    remap = {}

    def copy(i):
        if i < 0:
            return i
        if i in remap:
            return remap[i]
        plane, a, b = nodes[i]
        idx = len(new) // 8
        remap[i] = idx
        new.extend(bytes(8))
        struct.pack_into("<ihh", new, idx * 8, plane, copy(a), copy(b))
        return idx

    for m in range(len(lumps[14]) // 64):
        for h in (1, 2, 3):
            pos = 64 * m + 36 + 4 * h
            struct.pack_into("<i", lumps[14], pos, copy(struct.unpack_from("<i", lumps[14], pos)[0]))
    lumps[9] = new
    result.update(
        clipnodes=len(new) // 8,
        planes=len(lumps[1]) // 20,
        faces=len(lumps[7]) // 20,
        vertices=len(lumps[3]) // 12,
    )
    assert result["clipnodes"] < 32767 and result["planes"] < 32767 and result["colliders"] == 222, (
        result
    )
    dst = bytearray(raw[:124])
    for i in sorted(range(15), key=lambda i: struct.unpack_from("<i", raw, 4 + 8 * i)[0]):
        struct.pack_into("<ii", dst, 4 + i * 8, len(dst), len(lumps[i]))
        dst.extend(lumps[i])
        dst.extend(bytes(-len(dst) % 4))
    src.write_bytes(dst)
    (root / "furniture-hull-report.json").write_text(json.dumps(result, indent=2), encoding="utf8")
    print({k: v if k != "groups" else len(v) for k, v in result.items()})


if __name__ == "__main__":
    apply(pathlib.Path(sys.argv[1]))
