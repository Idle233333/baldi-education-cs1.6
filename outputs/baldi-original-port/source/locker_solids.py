"""每排红柜子共用一整块碰撞，柜门照样一扇贴一次。

转换结束时会自动跑，旧地图也能单独补。只合并同一个子模型里相邻的柜子，
否则贴着柜门走两步，就能体验一次平地刹车。
"""

import json
import pathlib
import re
from collections import defaultdict


def plane(axis, sign, d, tex, uv):
    u, v = (axis + 1) % 3, (axis + 2) % 3
    p = [0, 0, 0]
    p[axis] = d
    q, r = p[:], p[:]
    q[u] = 16 * sign
    r[v] = 16
    point = lambda xyz: (
        "( " + " ".join("%g" % x if x == int(x) else ("%.4f" % x).rstrip("0") for x in xyz) + " )"
    )
    return " ".join([point(q), point(p), point(r), tex, uv])


def close_lockers(root):
    root = pathlib.Path(root)
    src = root / "scene-manifest.json"
    manifest = json.loads(src.read_text("utf8"))
    if manifest.get("locker_runs"):
        return
    records = manifest["geometry"]
    fronts = [x for x in records if x["materials"] == ["Locker"]]
    if not fronts:
        return
    sides = [x for x in records if x["materials"] == ["LockerSide"]]
    groups = manifest["static_detail_groups"]
    owners = {o: g["targetname"] for g in groups for o in g["source_mesh_objects"]}
    front = next(x for x in manifest["textures"] if x["source_name"] == "Locker")
    side = next(x["name"] for x in manifest["textures"] if x["source_name"].startswith("LockerSide"))
    w, h = front["size"]
    map_file = root / "baldi_original.map"
    data = map_file.read_text("ascii")
    used = set()
    rows = defaultdict(list)
    for f in fronts:
        b = f["bounds"]
        k = 0 if b[0][0] == b[0][1] else 1
        t = 1 - k
        matches = [
            s
            for s in sides
            if all(abs(s["bounds"][t][i] - b[t][i]) < 0.01 for i in (0, 1))
            and any(abs(s["bounds"][k][i] - b[k][0]) < 0.01 for i in (0, 1))
        ]
        assert len(matches) == 1
        s = matches[0]
        assert s["game_object"] not in used
        used.add(s["game_object"])
        sign = 1 if abs(s["bounds"][k][1] - b[k][0]) < 0.01 else -1
        owner = owners[f["game_object"]]
        assert owners[s["game_object"]] == owner
        rows[k, sign, b[k][0], s["bounds"][k][int(sign < 0)], *b[2]].append(
            (b[t][0], b[t][1], owner, f["game_object"], s["game_object"])
        )
    assert len(used) == len(fronts) == len(sides)
    solids = defaultdict(list)
    runs = []
    for (k, sign, face, back, bottom, top), parts in sorted(rows.items()):
        t = 1 - k
        bands = []
        for part in sorted(parts):
            if not bands or part[0] > bands[-1][-1][1] + 0.01:
                bands.append([])
            bands[-1].append(part)
        for band in bands:
            # 有排九连柜，原图里两扇门叠了半扇。固定两端，把九张正面均分进去。
            start, end = band[0][0], band[-1][1]
            pitch = (end - start) / len(band)
            along = sign * (1 - 2 * k)
            a = [0, 0, 0]
            a[t] = along
            uv = "[ %d %d 0 %.6f ] [ 0 0 -1 %.6f ] 0 %.9f %.9f" % (
                a[0],
                a[1],
                -start * along * w / pitch,
                top * h / (top - bottom),
                pitch / w,
                (top - bottom) / h,
            )
            i = 0
            while i < len(band):
                name = band[i][2]
                j = i + 1
                while j < len(band) and band[j][2] == name:
                    j += 1
                lo, hi = round(start + i * pitch, 4), round(start + j * pitch, 4)
                lines = []
                for axis_index, direction, d in [
                    (k, sign, face),
                    (k, -sign, back),
                    (t, 1, hi),
                    (t, -1, lo),
                    (2, 1, top),
                    (2, -1, bottom),
                ]:
                    isfront = axis_index == k and direction == sign
                    tex = (
                        front["name"]
                        if isfront
                        else "NULL"
                        if axis_index == 2 and direction < 0
                        else side
                    )
                    axes = (
                        "[ 0 1 0 0 ] [ 0 0 -1 0 ] 0 1 1"
                        if axis_index == 0
                        else "[ 1 0 0 0 ] [ 0 0 -1 0 ] 0 1 1"
                        if axis_index == 1
                        else "[ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1"
                    )
                    lines.append(plane(axis_index, direction, d, tex, uv if isfront else axes))
                solids[name].append("{\n" + "\n".join(lines) + "\n}")
                runs.append(
                    dict(
                        targetname=name,
                        axis=k,
                        sign=sign,
                        front=face,
                        back=back,
                        lo=lo,
                        hi=hi,
                        bottom=bottom,
                        top=top,
                        pitch=pitch,
                        fronts=[x[3] for x in band[i:j]],
                        sides=[x[4] for x in band[i:j]],
                    )
                )
                i = j
    removed = 0
    for group in groups:
        name = group["targetname"]
        if name not in solids:
            continue
        start = data.index("\n", data.index('"targetname" "' + name + '"')) + 1
        end = data.index("\n}\n}", start) + 2
        original = re.findall(r"\{\n[^{}]*\n\}", data[start:end])
        assert len(original) == group["brushes"], (name, len(original))
        other = [br for br in original if front["name"] not in br and side not in br]
        removed += len(original) - len(other)
        new = other + solids[name]
        data = data[:start] + "\n".join(new) + data[end:]
        group["brushes"] = len(new)
    assert removed == len(fronts) * 3
    manifest["locker_runs"] = runs
    manifest["stats"].update(
        lockers=len(fronts), locker_solids=len(runs), detail_brushes=sum(g["brushes"] for g in groups)
    )
    manifest["conversion_notes"] = [
        s.replace("every original plane and UV is unchanged", "locker banks are sealed separately")
        for s in manifest["conversion_notes"]
    ]
    manifest["conversion_notes"].append(
        "Two-plate locker sides and separate fronts become full-height closed boxes in their existing static groups. The original front texture repeats once per door. Shared coplanar joints have no protruding edges."
    )
    map_file.write_text(data, encoding="ascii")
    src.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf8")
    print("Converted", len(fronts), "lockers into", len(runs), "sealed brushes")


if __name__ == "__main__":
    import sys

    close_lockers(sys.argv[1])
