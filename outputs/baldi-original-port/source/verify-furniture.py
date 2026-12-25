"""按站姿和蹲姿分别挨个试桌椅、柜子周围的碰撞。"""

import functools
import json
import math
import pathlib
import random
import sys
from collections import Counter

from school_bsp import BSP

root = pathlib.Path(sys.argv[1])

model = BSP(root / "baldi_original.bsp")
manifest = json.loads((root / "scene-manifest.json").read_text("utf8"))
report = json.loads((root / "furniture-hull-report.json").read_text("utf8"))
colliders = {r["source"]: r for r in json.loads((root / "furniture-colliders.json").read_text("utf8"))}
records = {r["game_object"]: r for r in manifest["geometry"]}


def index(name):
    return int(model.named[name]["model"][1:])


def project(corners):
    # 用分离轴独立验一遍。椅子有旋转，只看横竖两个方向会冤枉它。
    axes = [(1, 0), (0, 1)]
    for a in corners:
        for b in corners:
            dx = b[0] - a[0]
            dy = b[1] - a[1]
            length = math.hypot(dx, dy)
            if min(abs(dx), abs(dy)) < 0.003:
                continue
            nx, ny = dy / length, -dx / length
            if not any(abs(nx * x + ny * y) > 0.99999999 for x, y in axes):
                axes.append((nx, ny))
    out = []
    for nx, ny in axes:
        proj = [nx * x + ny * y for x, y, z in corners]
        expand = 16 * (abs(nx) + abs(ny))
        out.append((nx, ny, min(proj) - expand, max(proj) + expand))
    return out


def inside(p, axes):
    return all(lo <= p[0] * nx + p[1] * ny <= hi for nx, ny, lo, hi in axes)


def content(p, i, h):
    return model.hull_content((p[0], p[1], 36.05 if h == 1 else 18.05), i, h) == -2


def box(id):
    points = colliders[id]["points"]
    points = [[min(max(v, l), u) for v, (l, u) in zip(p, records[id]["bounds"])] for p in points]
    return project(points)


@functools.lru_cache(None)
def tree(i):
    if i < 0:
        return (0, 0)
    plane_id, a, b = model.clips[i]
    assert plane_id < len(model.planes)
    (n, d), (m, e) = [tree(j if j < 65521 else j - 65536) for j in (a, b)]
    return n + m + 1, max(d, e) + 1


random_points = random.Random(143)
errors = []
tests = Counter()
trees = [tree(r[9 + h]) for r in model.models for h in (1, 2, 3)]
assert max(x[0] for x in trees) < 32767
for name, ids in report["groups"].items():
    m = index(name)
    boxes = [box(id) for id in ids]
    for obj in ids:
        b = records[obj]["bounds"]
        probes = [tuple(random_points.uniform(l - 26, u + 26) for l, u in b[:2]) for _ in range(140)]
        for point in probes:
            expected = any(inside(point, axis) for axis in boxes)
            for h in (1, 3):
                tests["furniture_inside" if expected else "furniture_outside"] += 1
                if content(point, m, h) != expected:
                    errors.append((name, h, obj, point, expected))
front = next(r["name"] for r in manifest["textures"] if r["source_name"] == "Locker")
red = next(r["name"] for r in manifest["textures"] if r["source_name"].startswith("LockerSide"))
for run in manifest["locker_runs"]:
    axis = run["axis"]
    sign = run["sign"]
    face = run["front"]
    m = index(run["targetname"])

    def pos(t, depth, height):
        p = [0, 0, height]
        p[axis] = face + depth * sign
        p[1 - axis] = t
        return p

    for j in range(len(run["fronts"])):
        a = run["lo"] + (j + 0.5) * run["pitch"]
        for height in (2, 64, 100):
            hits = model.ray_faces(pos(a, 3, height), pos(a, -3, height), m)
            tests["locker_front_rays"] += 1
            if not hits or hits[0]["texture"] != front:
                errors.append(("front", run["targetname"], a, height))
        hits = model.ray_faces(pos(a, -10, 110), pos(a, -10, 94), m)
        tests["locker_top_rays"] += 1
        if not hits or hits[0]["texture"] != red:
            errors.append(("top", run["targetname"], a))
        for h in (1, 3):
            for step in range(-5, 6):
                t = a + step * run["pitch"] / 10
                tests["locker_front_probes"] += 1
                if not content(pos(t, 15.9, 0), m, h):
                    errors.append(("inside", run["targetname"], t, h))
                # 东北角两排柜子拐成直角，刚走出这一排，可能已经撞上了另一排。
                p = pos(t, 16.1, 0)
                adjacent = any(
                    other["targetname"] == run["targetname"]
                    and min(other["front"], other["back"]) - 16
                    <= p[other["axis"]]
                    <= max(other["front"], other["back"]) + 16
                    and other["lo"] - 16 <= p[1 - other["axis"]] <= other["hi"] + 16
                    for other in manifest["locker_runs"]
                    if other != run
                )
                tests["locker_corner_probes" if adjacent else "locker_clear_probes"] += 1
                if content(p, m, h) != adjacent:
                    errors.append(("outside", run["targetname"], t, h, adjacent))
result = dict(
    tests=tests,
    errors=len(errors),
    first_errors=errors[:6],
    max_remapped_nodes=max(x[0] for x in trees),
    max_depth=max(x[1] for x in trees),
    models=len(model.models),
    **{k: v for k, v in report.items() if k != "groups"},
)
(root / "furniture-validation.json").write_text(json.dumps(result, indent=2))
print(json.dumps(result, indent=2))
assert not errors
