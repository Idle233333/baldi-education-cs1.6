#!/usr/bin/env python3
"""用编译好的玩家碰撞盒检查寻路图。路不通就挪路点，桌椅留在原位。"""

import argparse
import collections
import heapq
import json
import math
import pathlib
import re
import struct

ap = argparse.ArgumentParser()
ap.add_argument("--map-dir", default="work/original-map")
args = ap.parse_args()
root = pathlib.Path(args.map_dir)
b = (root / "baldi_original.bsp").read_bytes()
lumps = [struct.unpack_from("<ii", b, 4 + 8 * i) for i in range(15)]
planes = [struct.unpack_from("<4fi", b, i) for i in range(lumps[1][0], sum(lumps[1]), 20)]


# clipnode 大于 32767 也可能是合法编号。只有末尾 15 个值代表负的 CONTENTS_*。
def clip_child(value):
    return value - 65536 if value >= 65521 else value


clips = [
    (plane, clip_child(a), clip_child(c))
    for plane, a, c in (struct.unpack_from("<iHH", b, i) for i in range(lumps[9][0], sum(lumps[9]), 8))
]
modeldata = [struct.unpack_from("<9f7i", b, i) for i in range(lumps[14][0], sum(lumps[14]), 64)]
head = modeldata[0][10]

entities = [
    dict(re.findall(r'"([^"]+)"\s+"([^"]*)"', entry))
    for entry in re.findall(r"\{([^{}]*)\}", b[lumps[0][0] : sum(lumps[0])].decode("latin1"))
]
STATIC_PREFIXES = ("original_static_detail_", "original_window_", "original_masked_")
static_models = []
for entity in entities:
    if entity.get("classname") != "func_wall" or not entity.get("targetname", "").startswith(
        STATIC_PREFIXES
    ):
        continue
    model = int(entity["model"][1:])
    data = modeldata[model]
    origin = tuple(float(v) for v in entity.get("origin", "0 0 0").split())
    angles = tuple(float(v) for v in entity.get("angles", "0 0 0").split())
    assert angles == (0.0, 0.0, 0.0), ("Rotated static collision model", entity["targetname"])
    # BSP 存的是模型本身的范围。站着的玩家还要占半宽 16、半高 36，各多留 1 单位。
    extent = (17.0, 17.0, 37.0)
    lo = tuple(data[k] + origin[k] - extent[k] for k in range(3))
    hi = tuple(data[k + 3] + origin[k] + extent[k] for k in range(3))
    static_models.append(
        {
            "name": entity["targetname"],
            "model": model,
            "head": data[10],
            "origin": origin,
            "lo": lo,
            "hi": hi,
        }
    )
# 这张网格只用来找附近的障碍，能不能走还得查各自的碰撞树。
# 每走一步就问遍全校桌椅，A* 也吃不消。
collision_cell = 256.0
collision_grid = collections.defaultdict(set)


def cells(lo, hi):
    for x in range(math.floor(lo[0] / collision_cell), math.floor(hi[0] / collision_cell) + 1):
        for y in range(math.floor(lo[1] / collision_cell), math.floor(hi[1] / collision_cell) + 1):
            yield x, y


for i, model in enumerate(static_models):
    for cell in cells(model["lo"], model["hi"]):
        collision_grid[cell].add(i)


def candidates(lo, hi):
    found = set()
    for cell in cells(lo, hi):
        found.update(collision_grid.get(cell, ()))
    return (
        static_models[i]
        for i in found
        if all(
            lo[k] <= static_models[i]["hi"][k] and hi[k] >= static_models[i]["lo"][k] for k in range(3)
        )
    )


def hull_content(p, n):
    while n >= 0:
        assert n < len(clips), ("Invalid clipnode", n, len(clips))
        pn, c0, c1 = clips[n]
        plane = planes[pn]
        d = sum(p[k] * plane[k] for k in range(3)) - plane[3]
        n = c0 if d >= 0 else c1
    return n


def hull_segment(a, z, n):
    if n < 0:
        return n != -2
    assert n < len(clips), ("Invalid clipnode", n, len(clips))
    pn, c0, c1 = clips[n]
    pl = planes[pn]
    da = sum(a[k] * pl[k] for k in range(3)) - pl[3]
    dz = sum(z[k] * pl[k] for k in range(3)) - pl[3]
    if da >= 0 and dz >= 0:
        return hull_segment(a, z, c0)
    if da < 0 and dz < 0:
        return hull_segment(a, z, c1)
    t = da / (da - dz)
    midpoint = tuple(a[k] + t * (z[k] - a[k]) for k in range(3))
    return hull_segment(a, midpoint, c0 if da >= 0 else c1) and hull_segment(
        midpoint, z, c0 if dz >= 0 else c1
    )


def local(p, model):
    return tuple(p[k] - model["origin"][k] for k in range(3))


def content(p):
    result = hull_content(p, head)
    if result == -2:
        return result
    for model in candidates(p, p):
        if hull_content(local(p, model), model["head"]) == -2:
            return -2
    return result


def segment(a, z):
    if not hull_segment(a, z, head):
        return False
    lo = tuple(min(a[k], z[k]) for k in range(3))
    hi = tuple(max(a[k], z[k]) for k in range(3))
    return all(
        hull_segment(local(a, model), local(z, model), model["head"]) for model in candidates(lo, hi)
    )


def dist(a, b):
    return math.dist(a, b)


manifest = json.loads((root / "scene-manifest.json").read_text("utf8"))
original = [tuple(p) for p in manifest.get("raw_nodes", manifest["nodes"])]
original_edges = manifest.get("raw_edges", manifest["edges"])
step = manifest["scale"] * 1.25
grid = set()
for r in manifest["geometry"]:
    if r["name"] != "Floor" or abs(r["bounds"][2][0]) > 0.1:
        continue
    box = r["bounds"]
    for ix in range(math.ceil(box[0][0] / step), math.floor(box[0][1] / step) + 1):
        for iy in range(math.ceil(box[1][0] / step), math.floor(box[1][1] / step) + 1):
            grid.add((ix, iy))
free_cells = {}


def point(q):
    return (round(q[0] * step, 3), round(q[1] * step, 3), 37.0)


def free(q):
    if q not in free_cells:
        free_cells[q] = q in grid and content(point(q)) != -2
    return free_cells[q]


def nearest(p):
    q = (round(p[0] / step), round(p[1] / step))
    candidates = []
    for x in range(q[0] - 4, q[0] + 5):
        for y in range(q[1] - 4, q[1] + 5):
            z = (x, y)
            if free(z):
                candidates.append((dist(p, point(z)), z))
    return min(candidates)[1] if candidates else None


nodes = []
node_ids = {}
remap = {}
moved = []
excluded = []
for i, p in enumerate(original):
    if content(p) == -2:
        q = nearest(p)
        if q is None:
            excluded.append(i)
            continue
        adjusted = point(q)
        moved.append({"source_node": i, "from": p, "to": adjusted})
    else:
        adjusted = p
    key = tuple(round(x, 3) for x in adjusted)
    if key not in node_ids:
        node_ids[key] = len(nodes)
        nodes.append(key)
    remap[i] = node_ids[key]
neighbors = [set() for _ in nodes]
edges = set()


def edge(a, b):
    if a == b:
        return
    edges.add(tuple(sorted((a, b))))
    neighbors[a].add(b)
    neighbors[b].add(a)


blocked = []
for a, b in original_edges:
    if a not in remap or b not in remap:
        continue
    a, b = remap[a], remap[b]
    if a == b:
        continue
    if segment(nodes[a], nodes[b]):
        edge(a, b)
    else:
        blocked.append((a, b))


def groups():
    color = {}
    components = []
    for i in range(len(nodes)):
        if i in color:
            continue
        c = len(components)
        group = []
        stack = [i]
        color[i] = c
        while stack:
            n = stack.pop()
            group.append(n)
            for j in neighbors[n]:
                if j not in color:
                    color[j] = c
                    stack.append(j)
        components.append(group)
    return color, components


clear_steps = {}


# 先在被挡住的两点附近找条绕路，再把能直走的中间点删掉。
def find_detour(a, b):
    start_cell = nearest(a)
    goal_cell = nearest(b)
    if start_cell is None or goal_cell is None:
        return None
    margin = 10
    minx = min(start_cell[0], goal_cell[0]) - margin
    maxx = max(start_cell[0], goal_cell[0]) + margin
    miny = min(start_cell[1], goal_cell[1]) - margin
    maxy = max(start_cell[1], goal_cell[1]) + margin
    queue = [(dist(start_cell, goal_cell), 0, start_cell)]
    previous = {}
    cost = {start_cell: 0}
    goal = False
    while queue:
        f, current_cost, q = heapq.heappop(queue)
        if current_cost != cost[q]:
            continue
        if q == goal_cell:
            goal = True
            break
        for dx, dy in [(1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, 1), (1, -1), (-1, -1)]:
            n = (q[0] + dx, q[1] + dy)
            if not (minx <= n[0] <= maxx and miny <= n[1] <= maxy) or not free(n):
                continue
            k = tuple(sorted((q, n)))
            if k not in clear_steps:
                clear_steps[k] = segment(point(q), point(n))
            if not clear_steps[k]:
                continue
            next_cost = current_cost + math.hypot(dx, dy)
            if next_cost >= cost.get(n, 1e99):
                continue
            cost[n] = next_cost
            previous[n] = q
            heapq.heappush(queue, (next_cost + dist(n, goal_cell), next_cost, n))
    if not goal:
        return None
    raw = [b]
    q = goal_cell
    while q != start_cell:
        raw.append(point(q))
        q = previous[q]
    raw.extend([point(start_cell), a])
    raw.reverse()
    result = [raw[0]]
    i = 0
    while i < len(raw) - 1:
        j = len(raw) - 1
        while j > i + 1 and not segment(raw[i], raw[j]):
            j -= 1
        if not segment(raw[i], raw[j]):
            return None
        result.append(raw[j])
        i = j
    return result


repaired = 0
for a, b in blocked:
    colors, components = groups()
    if colors[a] == colors[b]:
        continue
    route = find_detour(nodes[a], nodes[b])
    if route is None:
        continue
    prior = a
    for adjusted in route[1:-1]:
        adjusted = tuple(round(x, 3) for x in adjusted)
        if adjusted not in node_ids:
            node_ids[adjusted] = len(nodes)
            nodes.append(adjusted)
            neighbors.append(set())
        cur = node_ids[adjusted]
        edge(prior, cur)
        prior = cur
    edge(prior, b)
    repaired += 1
colors, components = groups()
largest = max(components, key=len)
keep = set(largest)
removed = [i for i in range(len(nodes)) if i not in keep]
# 桌脚之间就算空着，玩家进不去也不算一条路。
new_ids = {i: j for j, i in enumerate(sorted(keep))}
new_nodes = [nodes[i] for i in sorted(keep)]
new_edges = sorted((new_ids[a], new_ids[b]) for a, b in edges if a in keep and b in keep)
assert len(new_nodes) <= 1024, (len(new_nodes), "exceeds adapter limit")
assert all(content(p) != -2 for p in new_nodes)
assert all(segment(new_nodes[a], new_nodes[b]) for a, b in new_edges)
degree = collections.Counter(x for e in new_edges for x in e)
assert max(degree.values()) <= 8, max(degree.values())
report = {
    "source": "BSP v30 world and permanent static submodels player hull1",
    "static_collision_models": len(static_models),
    "static_collision_names": [model["name"] for model in static_models],
    "collision_broadphase_cell": collision_cell,
    "before_nodes": len(original),
    "before_solid_nodes": len(moved) + len(excluded),
    "moved_nodes": moved,
    "excluded_original_nodes": excluded,
    "repaired_component_links": repaired,
    "removed_inaccessible_pocket_nodes": removed,
    "nodes": len(new_nodes),
    "edges": len(new_edges),
    "components": 1,
    "max_degree": max(degree.values()),
    "all_nodes_empty": True,
    "all_edges_clear": True,
    "spawn_content": content(manifest["spawn_body"]),
}
manifest["raw_nodes"] = original
manifest["raw_edges"] = original_edges
manifest["nodes"] = new_nodes
manifest["edges"] = new_edges
manifest["nav_components"] = [len(new_nodes)]
manifest["navigation_validation"] = report
manifest["stats"].update(nav_nodes=len(new_nodes), nav_edges=len(new_edges))
(root / "scene-manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf8")
(root / "navigation-validation.json").write_text(json.dumps(report, indent=2), encoding="utf8")
nav = [
    line
    for line in (root / "baldi_original.bnav").read_text().splitlines()
    if not line.startswith(("node ", "edge "))
]
nav += ["node %d %.3f %.3f %.3f" % (i, *p) for i, p in enumerate(new_nodes)] + [
    "edge %d %d" % (a, b) for a, b in new_edges
]
(root / "baldi_original.bnav").write_text("\n".join(nav) + "\n", encoding="ascii")
print(
    {
        k: v
        for k, v in report.items()
        if k not in ["moved_nodes", "removed_inaccessible_pocket_nodes", "static_collision_names"]
    }
)
