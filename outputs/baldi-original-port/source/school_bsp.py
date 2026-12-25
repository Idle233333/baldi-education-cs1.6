"""读学校的 BSP v30。窗户、家具和寻路检查共用同一套坐标和面索引。"""

import math
import pathlib
import re
import struct

SOLID = -2


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def sub(a, b):
    return [x - y for x, y in zip(a, b)]


def add(a, b):
    return [x + y for x, y in zip(a, b)]


def mul(a, s):
    return [x * s for x in a]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


class BSP:
    def __init__(self, path):
        self.data = pathlib.Path(path).read_bytes()
        if struct.unpack_from("<i", self.data)[0] != 30:
            raise ValueError("Expected BSP v30")
        self.lumps = [struct.unpack_from("<ii", self.data, 4 + 8 * i) for i in range(15)]

        def records(lump, fmt, size):
            start, size_bytes = self.lumps[lump]
            return [
                struct.unpack_from(fmt, self.data, p) for p in range(start, start + size_bytes, size)
            ]

        self.planes = records(1, "<4fi", 20)
        self.verts = records(3, "<3f", 12)
        self.nodes = records(5, "<i2h6h2H", 24)
        self.texinfo = records(6, "<8f2i", 40)
        self.rawfaces = records(7, "<Hhihh4Bi", 20)
        self.clips = records(9, "<iHH", 8)
        self.leaves = records(10, "<2i6h2H4B", 28)
        self.edges = records(12, "<2H", 4)
        self.surfedges = [v[0] for v in records(13, "<i", 4)]
        self.models = records(14, "<9f7i", 64)
        start, n = self.lumps[0]
        self.entities = [
            dict(re.findall(r'"([^"\n]+)"\s+"([^"\n]*)"', s))
            for s in re.findall(r"\{([^{}]*)\}", self.data[start : start + n].decode("ascii"))
        ]
        self.named = {e.get("targetname"): e for e in self.entities if e.get("targetname")}
        self.textures = []
        start, n = self.lumps[2]
        count = struct.unpack_from("<i", self.data, start)[0]
        for offset in struct.unpack_from("<%di" % count, self.data, start + 4):
            if offset < 0:
                self.textures.append(None)
                continue
            p = start + offset
            name, w, h, m0, m1, m2, m3 = struct.unpack_from("<16s6I", self.data, p)
            self.textures.append(
                {
                    "name": name.split(b"\0", 1)[0].decode("ascii"),
                    "width": w,
                    "height": h,
                    "pixels": self.data[p + m0 : p + m0 + w * h] if m0 else b"",
                }
            )
        self.faces = []
        for i, f in enumerate(self.rawfaces):
            vs = []
            for se in self.surfedges[f[2] : f[2] + f[3]]:
                edge = self.edges[abs(se)]
                vs.append(self.verts[edge[0 if se >= 0 else 1]])
            ti = self.texinfo[f[4]]
            self.faces.append(
                {
                    "id": i,
                    "plane": self.planes[f[0]],
                    "side": f[1],
                    "vertices": vs,
                    "texinfo": ti,
                    "texture": self.textures[ti[8]],
                    "bounds": [[min(v[k] for v in vs), max(v[k] for v in vs)] for k in range(3)],
                }
            )
        self._pvs = {}
        self.world_cells = {}
        for face in self.faces[self.models[0][14] : self.models[0][14] + self.models[0][15]]:
            bounds = face["bounds"]
            ranges = [range(math.floor(v[0] / 128), math.floor(v[1] / 128) + 1) for v in bounds]
            for x in ranges[0]:
                for y in ranges[1]:
                    for z in ranges[2]:
                        self.world_cells.setdefault((x, y, z), []).append(face["id"])

    # 先沿射线穿过的格子挑候选面，没必要让隔壁教室也参加点名。
    def world_ray_candidates(self, a, b):
        delta = sub(b, a)
        cell = [math.floor(v / 128) for v in a]
        step = [1 if v > 0 else -1 if v < 0 else 0 for v in delta]
        tmax = []
        tdelta = []
        for k in range(3):
            tdelta.append(128 / abs(delta[k]) if delta[k] else float("inf"))
            tmax.append(
                (((cell[k] + (1 if step[k] > 0 else 0)) * 128) - a[k]) / delta[k]
                if delta[k]
                else float("inf")
            )
        ids = set()
        while True:
            ids.update(self.world_cells.get(tuple(cell), []))
            t = min(tmax)
            if t > 1:
                break
            for k in range(3):
                if tmax[k] <= t + 1e-12:
                    cell[k] += step[k]
                    tmax[k] += tdelta[k]
        return ids

    def leaf(self, p, model=0):
        node = self.models[model][9]
        while node >= 0:
            n = self.nodes[node]
            plane = self.planes[n[0]]
            node = n[1] if dot(p, plane[:3]) >= plane[3] else n[2]
        return -node - 1

    def hull_content(self, p, model=0, hull=1):
        node = self.models[model][9 + hull]
        if hull == 0:
            return self.leaves[self.leaf(p, model)][0]
        while node >= 0:
            n = self.clips[node]
            plane = self.planes[n[0]]
            node = n[1] if dot(p, plane[:3]) >= plane[3] else n[2]
            if node >= 65520:
                node -= 65536
        return node

    def world_line(self, a, b):
        def walk(a, b, node, lo, hi):
            if node < 0:
                leaf = -node - 1
                return [(lo, hi, leaf, self.leaves[leaf][0])]
            n = self.nodes[node]
            pl = self.planes[n[0]]
            da = dot(a, pl[:3]) - pl[3]
            db = dot(b, pl[:3]) - pl[3]
            if da >= 0 and db >= 0:
                return walk(a, b, n[1], lo, hi)
            if da < 0 and db < 0:
                return walk(a, b, n[2], lo, hi)
            fraction = da / (da - db)
            middle = add(a, mul(sub(b, a), fraction))
            midt = lo + (hi - lo) * fraction
            return walk(a, middle, n[1] if da >= 0 else n[2], lo, midt) + walk(
                middle, b, n[1] if db >= 0 else n[2], midt, hi
            )

        return walk(a, b, self.models[0][9], 0.0, 1.0)

    # PVS 把连续的零存成一对字节，头一个是零，后一个才是重复次数。
    def pvs(self, leaf):
        if leaf in self._pvs:
            return self._pvs[leaf]
        off = self.leaves[leaf][1]
        count = (len(self.leaves) - 1 + 7) // 8
        if off < 0:
            result = None
        else:
            p = self.lumps[4][0] + off
            result = bytearray()
            while len(result) < count:
                v = self.data[p]
                p += 1
                if v:
                    result.append(v)
                else:
                    result.extend(bytes(self.data[p]))
                    p += 1
            result = bytes(result[:count])
        self._pvs[leaf] = result
        return result

    def visible(self, a, b):
        if not self.lumps[4][1]:
            return False
        if a == 0 or b == 0:
            return False
        if a == b:
            return True
        bits = self.pvs(a)
        return bits is not None and bool(bits[(b - 1) // 8] & (1 << ((b - 1) % 8)))

    def ray_faces(self, a, b, model=0, face_ids=None):
        delta = sub(b, a)
        hits = []
        m = self.models[model]
        if face_ids is None and model == 0:
            face_ids = self.world_ray_candidates(a, b)
        for face in (
            [self.faces[i] for i in face_ids]
            if face_ids is not None
            else self.faces[m[14] : m[14] + m[15]]
        ):
            pl = face["plane"]
            divisor = dot(delta, pl[:3])
            if abs(divisor) < 1e-9:
                continue
            t = (pl[3] - dot(a, pl[:3])) / divisor
            if t < -0.00001 or t > 1.00001:
                continue
            p = add(a, mul(delta, t))
            if any(
                p[k] < face["bounds"][k][0] - 0.002 or p[k] > face["bounds"][k][1] + 0.002
                for k in range(3)
            ):
                continue
            signs = [
                dot(cross(sub(v2, v1), sub(p, v1)), pl[:3])
                for v1, v2 in zip(face["vertices"], face["vertices"][1:] + face["vertices"][:1])
            ]
            if min(signs) < -0.02 and max(signs) > 0.02:
                continue
            texture = face["texture"]
            ti = face["texinfo"]
            pixel = None
            if texture and texture["pixels"]:
                s = math.floor(dot(p, ti[:3]) + ti[3]) % texture["width"]
                v = math.floor(dot(p, ti[4:7]) + ti[7]) % texture["height"]
                pixel = texture["pixels"][v * texture["width"] + s]
            hits.append(
                {
                    "t": t,
                    "point": p,
                    "face": face["id"],
                    "texture": texture["name"] if texture else None,
                    "texel": pixel,
                    "transparent": bool(texture and texture["name"].startswith("{") and pixel == 255),
                    "normal": mul(pl[:3], -1 if face["side"] else 1),
                }
            )
        return sorted(hits, key=lambda x: x["t"])
