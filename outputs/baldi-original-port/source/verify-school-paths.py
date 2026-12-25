"""从出生点出发，七本笔记都要够得着，四个出口都要走得到。"""

import collections
import json
import math
import pathlib
import sys

from school_bsp import BSP

root = pathlib.Path(sys.argv[1])

school = BSP(root / "baldi_original.bsp")
nav = [
    line.split()
    for line in (root / "baldi_original.bnav").read_text().splitlines()
    if line and not line.startswith("#")
]
nodes = {int(row[1]): tuple(map(float, row[2:5])) for row in nav if row[0] == "node"}
spawn = next(tuple(map(float, row[1:4])) for row in nav if row[0] == "spawn")
edges = collections.defaultdict(set)
for row in nav:
    if row[0] != "edge":
        continue
    a, b = map(int, row[1:])
    edges[a].add(b)
    edges[b].add(a)
models = [
    int(e["model"][1:])
    for e in school.entities
    if e.get("classname") == "func_wall"
    and e.get("targetname", "").startswith(
        ("original_static_detail_", "original_window_", "original_masked_")
    )
]


def nearby(a, b, h):
    padding = (16, 16, 36) if h == 1 else (0, 0, 0)
    for i in models:
        model = school.models[i]
        if all(
            min(a[k], b[k]) <= model[k + 3] + padding[k] and max(a[k], b[k]) >= model[k] - padding[k]
            for k in range(3)
        ):
            yield i


# 眼睛看得见不代表脚下过得去，拾取射线和玩家碰撞分两次测。
def can_see(a, b):
    if any(part[-1] == -2 for part in school.world_line(a, b)):
        return False
    return not any(school.ray_faces(a, b, i) for i in nearby(a, b, 0))


def can_walk(a, b):
    def trace(n, left_point, right_point):
        if n >= 65521:
            n -= 65536
        if n < 0:
            return n != -2
        plane, left, right = school.clips[n]
        v = school.planes[plane]
        d = sum(left_point[k] * v[k] for k in range(3)) - v[3]
        e = sum(right_point[k] * v[k] for k in range(3)) - v[3]
        if d >= 0 and e >= 0:
            return trace(left, left_point, right_point)
        if d < 0 and e < 0:
            return trace(right, left_point, right_point)
        p = tuple(left_point[k] + (right_point[k] - left_point[k]) * d / (d - e) for k in range(3))
        return trace(left if d >= 0 else right, left_point, p) and trace(
            left if e >= 0 else right, p, right_point
        )

    return trace(school.models[0][10], a, b) and all(
        trace(school.models[i][10], a, b) for i in nearby(a, b, 1)
    )


start = next(
    i for i in sorted(nodes, key=lambda i: math.dist(nodes[i], spawn)) if can_walk(spawn, nodes[i])
)
queue = collections.deque([start])
dist = {start: 0}
while queue:
    i = queue.popleft()
    for j in edges[i]:
        if i < j:
            assert can_walk(nodes[i], nodes[j]), (i, j)
        if j not in dist:
            dist[j] = 1 + dist[i]
            queue.append(j)
assert len(dist) == len(nodes)
report = dict(
    spawn=spawn,
    start=start,
    reached=len(dist),
    edges=sum(map(len, edges.values())) // 2,
    books=[],
    exits=[],
)
for row in nav:
    if row[0] not in ("book", "exit"):
        continue
    target = tuple(map(float, row[2:5]))
    for i in sorted(nodes, key=lambda i: math.dist(nodes[i], target)):
        eye = (*nodes[i][:2], 63.03)
        if row[0] == "book":
            if math.dist(eye, target) <= 128 and can_see(eye, target):
                report["books"].append(
                    dict(id=int(row[1]), node=i, dist=round(math.dist(eye, target), 3), steps=dist[i])
                )
                break
        elif math.dist(nodes[i], target) <= 80:
            report["exits"].append(
                dict(id=int(row[1]), node=i, dist=round(math.dist(nodes[i], target), 3), steps=dist[i])
            )
            break
    else:
        raise RuntimeError("Unreachable target " + str(row))
assert len(report["books"]) == 7 and len(report["exits"]) == 4
(root / "school-paths-validation.json").write_text(json.dumps(report, indent=2))
print(report)
