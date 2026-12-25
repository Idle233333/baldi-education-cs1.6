"""学校和两个隐藏房间共用的 Unity 坐标、笔刷和 WAD 转换。"""

import argparse
import collections
import hashlib
import math
import pathlib
import struct
import sys


def xyz(a):
    return (a.x, a.y, a.z)


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def mul(a, b):
    return tuple(x * b for x in a)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def length(a):
    return math.sqrt(dot(a, a))


def norm(a):
    size = length(a)
    return mul(a, 1 / size) if size > 1e-10 else (0.0, 0.0, 0.0)


def snap(a):
    return tuple(round(x, 3) for x in a)


def gold_normal(a):
    return norm((a[0], a[2], a[1]))


IDENTITY = ((1.0, 0.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (0.0, 0.0, 0.0, 1.0))


def matmul(a, b):
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)) for i in range(4))


def transform_point(a, p):
    return tuple(sum(a[i][j] * p[j] for j in range(3)) + a[i][3] for i in range(3))


def transform_direction(a, p):
    return tuple(sum(a[i][j] * p[j] for j in range(3)) for i in range(3))


def transform_normal(a, p):
    # 模型各轴缩放不一致时，法线得用逆转置。直接乘顶点矩阵会让斜面跑偏。
    c0 = tuple(a[i][0] for i in range(3))
    c1 = tuple(a[i][1] for i in range(3))
    c2 = tuple(a[i][2] for i in range(3))
    det = dot(c0, cross(c1, c2))
    if abs(det) < 1e-12:
        return norm(transform_direction(a, p))
    return norm(
        mul(
            add(add(mul(cross(c1, c2), p[0]), mul(cross(c2, c0), p[1])), mul(cross(c0, c1), p[2])),
            1 / det,
        )
    )


def local_matrix(t):
    x, y, z, w = t.m_LocalRotation.x, t.m_LocalRotation.y, t.m_LocalRotation.z, t.m_LocalRotation.w
    s = xyz(t.m_LocalScale)
    p = xyz(t.m_LocalPosition)
    r = (
        (1 - 2 * y * y - 2 * z * z, 2 * x * y - 2 * z * w, 2 * x * z + 2 * y * w),
        (2 * x * y + 2 * z * w, 1 - 2 * x * x - 2 * z * z, 2 * y * z - 2 * x * w),
        (2 * x * z - 2 * y * w, 2 * y * z + 2 * x * w, 1 - 2 * x * x - 2 * y * y),
    )
    return tuple(tuple(r[i][j] * s[j] for j in range(3)) + (p[i],) for i in range(3)) + (
        (0.0, 0.0, 0.0, 1.0),
    )


def asset_key(p):
    r = p.deref()
    return (pathlib.Path(r.assets_file.name).name, r.path_id)


def fmt(a):
    return " ".join(("%0.6f" % x).rstrip("0").rstrip(".") if abs(x) > 1e-9 else "0" for x in a)


def plane_points(n, p):
    a = (0.0, 0.0, 1.0) if abs(n[2]) < 0.9 else (0.0, 1.0, 0.0)
    u = norm(cross(a, n))
    w = cross(n, u)
    return (add(p, mul(u, 16)), p, add(p, mul(w, 16)))


def default_axes(n):
    a = (1.0, 0.0, 0.0) if abs(n[0]) < 0.8 else (0.0, 1.0, 0.0)
    u = norm(sub(a, mul(n, dot(a, n))))
    return u, mul(cross(n, u), -1)


def uv_axes(points, uvs, mat):
    p0, p1, p2 = points
    d1 = sub(p1, p0)
    d2 = sub(p2, p0)
    aa = dot(d1, d1)
    bb = dot(d1, d2)
    cc = dot(d2, d2)
    den = aa * cc - bb * bb
    if abs(den) < 1e-12:
        raise ValueError("Degenerate UV triangle")
    w, h = mat["texture"]["size"]
    sc = mat["scale"]
    off = mat["offset"]
    values = [((uv[0] * sc[0] + off[0]) * w, (1 - uv[1] * sc[1] - off[1]) * h) for uv in uvs]
    result = []
    for k in range(2):
        e1 = values[1][k] - values[0][k]
        e2 = values[2][k] - values[0][k]
        axis = add(mul(d1, (e1 * cc - e2 * bb) / den), mul(d2, (e2 * aa - e1 * bb) / den))
        lng = length(axis)
        if lng < 1e-6:
            axis = default_axes(norm(cross(d1, d2)))[k]
            lng = 1
        result.append((mul(axis, 1 / lng), values[0][k] - dot(p0, axis), 1 / lng))
    return result


def brush_face(n, p, tex="NULL", axes=None):
    if axes is None:
        axes = [(a, 0.0, 1.0) for a in default_axes(n)]
    pts = plane_points(n, p)
    u, vv = axes
    return "( %s ) ( %s ) ( %s ) %s [ %s %s ] [ %s %s ] 0 %.6f %.6f" % (
        *[fmt(p) for p in pts],
        tex,
        fmt(u[0]),
        fmt([u[1]]),
        fmt(vv[0]),
        fmt([vv[1]]),
        u[2],
        vv[2],
    )


def brush(lines):
    return "{\n" + "\n".join(lines) + "\n}"


def entity(kv, brushes=()):
    return (
        "{\n"
        + "\n".join('"%s" "%s"' % (k, v) for k, v in kv.items())
        + "\n"
        + "\n".join(brushes)
        + "\n}"
    )


def planar_hull(points, n):
    u, vv = default_axes(n)
    proj = sorted(set((round(dot(p, u), 5), round(dot(p, vv), 5), p) for p in points))

    def cr(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])

    lo = []
    hi = []
    for p in proj:
        while len(lo) > 1 and cr(lo[-2], lo[-1], p) <= 0.0001:
            lo.pop()
        lo.append(p)
    for p in reversed(proj):
        while len(hi) > 1 and cr(hi[-2], hi[-1], p) <= 0.0001:
            hi.pop()
        hi.append(p)
    out = [p[2] for p in lo[:-1] + hi[:-1]]
    if len(out) > 2 and dot(cross(sub(out[1], out[0]), sub(out[2], out[0])), n) < 0:
        out.reverse()
    return out


def cap_axes(n, axes, p):
    # 把墙面的 UV 折到侧边，公共边的采样点要对齐。
    # 不然一拐弯，砖缝就凭空跳了半截。
    projected = [sub(a, mul(n, dot(a, n))) for a, shift, scale in axes]
    for i in range(2):
        if length(projected[i]) < 0.001:
            projected[i] = cross(n, projected[1 - i])
    result = []
    for (old, shift, scale), axis in zip(axes, projected):
        axis = norm(axis)
        result.append((axis, shift + (dot(p, old) - dot(p, axis)) / scale, scale))
    return result


def components(tris, verts):
    # 先按共用顶点分组。两张桌子一起算凸包，中间的过道也会变成实心的。
    parent = list(range(len(tris)))
    lookup = {}

    def root(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for j, t in enumerate(tris):
        for i in t:
            key = verts[i]
            if key in lookup:
                parent[root(j)] = root(lookup[key])
            else:
                lookup[key] = j
    groups = collections.defaultdict(list)
    for i, t in enumerate(tris):
        groups[root(i)].append(t)
    return list(groups.values())


def wad_texture(tx):
    from PIL import Image

    im = tx["image"]
    w, h = im.size
    mask = tx["name"].startswith("{")
    q = im.convert("RGB").quantize(colors=255 if mask else 256, method=Image.Quantize.MEDIANCUT)
    pal = (q.getpalette() or [])[:768]
    pal += [0] * (768 - len(pal))
    if mask:
        pal[765:768] = [0, 0, 255]
    data = []
    for l in range(4):
        sz = (w >> l, h >> l)
        small = im.resize(sz, Image.Resampling.NEAREST)
        qi = small.convert("RGB").quantize(palette=q, dither=Image.Dither.NONE)
        raw = bytearray(qi.tobytes())
        if mask:
            for k, a in enumerate(small.getchannel("A").tobytes()):
                if a < 128:
                    raw[k] = 255
        data.append(bytes(raw))
    offs = [40]
    for d in data[:-1]:
        offs.append(offs[-1] + len(d))
    return (
        tx["name"].encode().ljust(16, b"\0")
        + struct.pack("<6I", w, h, *offs)
        + b"".join(data)
        + struct.pack("<H", 256)
        + bytes(pal)
        + b"\0\0"
    )


def merge_brush_twins(brushes):
    import re

    merged = {}
    order = []
    for b in brushes:
        faces = []
        for line in b.splitlines()[1:-1]:
            groups = re.findall(r"\( ([^)]*) \)", line)
            pts = [tuple(map(float, x.split())) for x in groups]
            n = norm(cross(sub(pts[0], pts[1]), sub(pts[2], pts[1])))
            d = dot(n, pts[1])
            key = tuple(round(x, 3) for x in n) + (round(d, 2),)
            faces.append((key, line))
        key = tuple(sorted(k for k, l in faces))
        if key not in merged:
            merged[key] = dict(faces)
            order.append(key)
        else:
            for k, line in faces:
                if " NULL " not in line:
                    merged[key][k] = line
    return [brush(list(merged[k].values())) for k in order]


def complete_masked_backfaces(brushes):
    # 外窗背面没贴图时，借正面的窗框和 UV 用一下。
    # 只填 NULL 面，别把内窗另一侧本来就有的材质盖掉。
    import re

    result = []
    for b in brushes:
        lines = b.splitlines()[1:-1]
        faces = []
        for line in lines:
            pts = [tuple(map(float, x.split())) for x in re.findall(r"\( ([^)]*) \)", line)]
            n = norm(cross(sub(pts[0], pts[1]), sub(pts[2], pts[1])))
            tex = line.split(" ) ")[-1].split(" [ ")[0]
            faces.append((n, tex, line))
        filled = []
        for n, tex, line in faces:
            if tex == "NULL":
                original = next(
                    (src for sn, st, src in faces if st.startswith("{") and dot(n, sn) < -0.9999), None
                )
                if original:
                    original_tex = original.split(" ) ")[-1].split(" [ ")[0]
                    line = (
                        line.split(" NULL ")[0]
                        + " "
                        + original_tex
                        + " [ "
                        + original.split(" [ ", 1)[1]
                    )
            filled.append(line)
        result.append(brush(filled))
    return result


def sky_box(lo, hi):
    lines = []
    for ax in range(3):
        for sign in (-1, 1):
            n = tuple(sign if k == ax else 0 for k in range(3))
            p = [0.0, 0.0, 0.0]
            p[ax] = lo[ax] if sign < 0 else hi[ax]
            lines.append(brush_face(n, p, "sky"))
    return brush(lines)


def pawn_vec(a):
    return "{ " + ", ".join("%.6f" % v for v in a) + " }"


def write_wad(path, textures):
    # 12 字节的文件头后面先放像素，最后再写目录。偏移从文件开头算。
    body = bytearray()
    entries = []
    for texture in textures:
        data = wad_texture(texture)
        entries.append(
            struct.pack(
                "<iiiBBH16s", 12 + len(body), len(data), len(data), 0x43, 0, 0, texture["name"].encode()
            )
        )
        body.extend(data)
    header = struct.pack("<4sii", b"WAD3", len(entries), 12 + len(body))
    path.write_bytes(header + body + b"".join(entries))


def group_by_plane(triangles, vertices, normals):
    planes = collections.defaultdict(list)
    for triangle in triangles:
        a, b, c = (vertices[i] for i in triangle)
        normal = norm(cross(sub(b, a), sub(c, a)))
        if length(normal) < 0.5:
            continue
        # 负缩放会把顶点顺序翻过来。拿三个顶点的平均法线认正面。
        average = norm(tuple(sum(normals[i][k] for i in triangle) for k in range(3)))
        if dot(normal, average) < 0:
            normal = mul(normal, -1)
        key = (tuple(round(x, 3) for x in normal), round(dot(normal, a), 2))
        planes[key].append((triangle, normal))
    return planes


def is_convex_solid(planes, triangles, vertices):
    if len(planes) < 4:
        return False
    points = {vertices[i] for triangle in triangles for i in triangle}
    for faces in planes.values():
        triangle, normal = faces[0]
        origin = vertices[triangle[0]]
        # 凸体的每个顶点都在所有面的内侧，给原始浮点坐标留一点误差。
        if not all(dot(normal, sub(p, origin)) < 0.04 for p in points):
            return False
    return True


def solid_brush(planes, vertices, uvs, material):
    lines = []
    kept = []
    for faces in planes.values():
        triangle, normal = faces[0]
        origin = vertices[triangle[0]]
        if any(
            dot(normal, other) > 0.9999999
            and abs(dot(normal, sub(point, origin))) < 0.025
            and abs(dot(other, sub(point, origin))) < 0.025
            for other, point in kept
        ):
            continue
        kept.append((normal, origin))
        axes = uv_axes([vertices[i] for i in triangle], [uvs[i] for i in triangle], material)
        lines.append(brush_face(normal, origin, material["texture"]["name"], axes))
    return brush(lines)


def triangle_area(a, b, c):
    return length(cross(sub(b, a), sub(c, a))) / 2


def patch_polygons(patch, vertices, normal):
    outline = planar_hull([vertices[i] for triangle in patch for i in triangle], normal)
    if len(outline) < 3:
        return
    # 轮廓面积大了一截，说明里面有缺口。别一抹平就把门洞给砌上了。
    area = sum(triangle_area(vertices[a], vertices[b], vertices[c]) for a, b, c in patch)
    outer_area = sum(
        triangle_area(outline[0], outline[i], outline[i + 1]) for i in range(1, len(outline) - 1)
    )
    if abs(outer_area - area) < max(0.1, area * 0.001):
        yield outline, patch[0]
    else:
        for triangle in patch:
            yield [vertices[i] for i in triangle], triangle


class Level:
    """每张图有自己的坐标原点、对象编号和缓存。换图时直接换一份。"""

    def __init__(self, env, scene, out, scale, offset=(0.0, 0.0, 0.0), school=False):
        self.env = env
        self.scene = scene
        self.scale = scale
        self.offset = offset
        self.out = out
        self.out.mkdir(exist_ok=True, parents=True)
        (out / "textures").mkdir(exist_ok=True)
        self.meshes = {}
        self.materials = {}
        self.textures = {}
        self.world_meshes = {}
        self.wall_panels = []
        self.door_openings = []
        self.wall_seams = []
        self.omitted = []
        self.objects = {}
        self.transform_ids = {}
        self.transforms = {}
        self.components = collections.defaultdict(dict)
        self._world = {}
        self._active = {}
        kinds = {
            "Transform",
            "MeshFilter",
            "MeshRenderer",
            "MeshCollider",
            "SpriteRenderer",
            "BoxCollider",
        }
        if school:
            kinds.add("CharacterController")
        for record in scene.objects.values():
            kind = record.type.name
            if kind == "GameObject":
                self.objects[record.path_id] = record.parse_as_object()
            elif kind in kinds:
                data = record.parse_as_object()
                owner = data.m_GameObject.m_PathID
                self.components[owner][kind] = (record, data)
                if kind == "Transform":
                    self.transforms[record.path_id] = data
                    self.transform_ids[owner] = record.path_id

    def to_gold(self, point):
        # Unity 的 Y 朝上，GoldSrc 的 Z 朝上。学校还要减去 X、Z 偏移。
        x, y, z = point
        return snap(
            ((x - self.offset[0]) * self.scale, (z - self.offset[2]) * self.scale, y * self.scale)
        )

    def world_matrix(self, tid):
        if not tid:
            return IDENTITY
        if tid not in self._world:
            transform = self.transforms[tid]
            parent = self.world_matrix(transform.m_Father.m_PathID)
            self._world[tid] = matmul(parent, local_matrix(transform))
        return self._world[tid]

    def active(self, object_id):
        if object_id not in self._active:
            transform = self.transforms.get(self.transform_ids.get(object_id))
            parent = transform.m_Father.m_PathID if transform else 0
            self._active[object_id] = bool(self.objects[object_id].m_IsActive) and (
                not parent or self.active(self.transforms[parent].m_GameObject.m_PathID)
            )
        return self._active[object_id]

    def position(self, g):
        return transform_point(self.world_matrix(self.transform_ids[g]), (0.0, 0.0, 0.0))

    def ancestry(self, g):
        result = []
        while g:
            result.append(self.objects[g].m_Name)
            t = self.transforms.get(self.transform_ids.get(g))
            g = (
                self.transforms[t.m_Father.m_PathID].m_GameObject.m_PathID
                if t and t.m_Father.m_PathID
                else 0
            )
        return result

    def mesh(self, p):
        from UnityPy.helpers.MeshHelper import MeshHandler

        key = asset_key(p)
        if key not in self.meshes:
            m = p.deref_parse_as_object()
            h = MeshHandler(m)
            h.process()
            tri = h.get_triangles()
            for i, sm in enumerate(m.m_SubMeshes):
                if getattr(sm, "baseVertex", 0):
                    tri[i] = [tuple(v + sm.baseVertex for v in t) for t in tri[i]]
            self.meshes[key] = (m, h, tri)
        return self.meshes[key]

    def texture(self, image, key, label):
        from PIL import Image

        name = (
            "{" if "A" in image.getbands() and image.getchannel("A").getextrema()[0] < 128 else "b"
        ) + hashlib.sha1(str(key).encode()).hexdigest()[:12]
        if name in self.textures:
            return self.textures[name]
        image = image.convert("RGBA")
        image.save(self.out / "textures" / (name + ".png"))
        original_size = image.size
        # GoldSrc 要求宽高是 16 的倍数。能原尺寸塞进去就别再缩一遍。
        target = tuple(max(16, min(512, math.ceil(i / 16) * 16)) for i in image.size)
        if target != image.size:
            image = image.resize(target, Image.Resampling.NEAREST)
        self.textures[name] = {
            "name": name,
            "image": image,
            "key": key,
            "source_name": label,
            "original_size": original_size,
            "size": image.size,
        }
        return self.textures[name]

    def material(self, p):
        from PIL import Image

        key = asset_key(p)
        if key in self.materials:
            return self.materials[key]
        m = p.deref_parse_as_object()
        texenv = dict(m.m_SavedProperties.m_TexEnvs).get("_MainTex")
        if not texenv or not texenv.m_Texture.m_PathID:
            color = dict(m.m_SavedProperties.m_Colors).get("_Color")
            if color is None:
                self.materials[key] = None
                return None
            rgba = tuple(max(0, min(255, round(c * 255))) for c in (color.r, color.g, color.b, color.a))
            tx = self.texture(
                Image.new("RGBA", (16, 16), rgba),
                ("serialized_material_color", key, rgba),
                m.m_Name + " (original uniform color)",
            )
            result = {
                "texture": tx,
                "scale": (1.0, 1.0),
                "offset": (0.0, 0.0),
                "material": m.m_Name,
                "key": key,
                "original_uniform_color": rgba,
            }
            self.materials[key] = result
            return result
        t = texenv.m_Texture.deref_parse_as_object()
        image = t.image.convert("RGBA")
        color = dict(m.m_SavedProperties.m_Colors).get("_Color")
        if color and any(abs(c - 1) > 0.001 for c in (color.r, color.g, color.b)):
            channels = list(image.split())
            for i, c in enumerate([color.r, color.g, color.b]):
                channels[i] = channels[i].point(lambda x, c=c: round(x * c))
            image = Image.merge("RGBA", channels)
        tx = self.texture(image, (key, asset_key(texenv.m_Texture)), t.m_Name)
        result = {
            "texture": tx,
            "scale": (texenv.m_Scale.x, texenv.m_Scale.y),
            "offset": (texenv.m_Offset.x, texenv.m_Offset.y),
            "material": m.m_Name,
            "key": key,
        }
        self.materials[key] = result
        return result

    def seal_wall_endpoints(self, poly, n, depth, source):
        # 只有两面墙真的相交，才给墙头补半个厚度。
        # 全校墙皮都往外糊一层，最先遭殃的就是门口。
        if abs(n[2]) > 0.001 or max(abs(n[0]), abs(n[1])) < 0.9999:
            return poly
        ax = max(range(2), key=lambda k: abs(n[k]))
        along = 1 - ax
        box = [[min(p[k] for p in poly), max(p[k] for p in poly)] for k in range(3)]
        if len(poly) != 4 or box[ax][1] - box[ax][0] > 0.01:
            return poly
        changes = {}
        for side in (0, 1):
            edge = box[along][side]
            center = box[ax][0]
            # 这里挨着门框，给人留条路，别把门洞也补了。
            if any(
                b[ax][0] - depth <= center <= b[ax][1] + depth
                and b[along][0] - depth <= edge <= b[along][1] + depth
                and b[2][0] < box[2][1]
                and b[2][1] > box[2][0]
                for b in self.door_openings
            ):
                continue
            joins = [
                w
                for w in self.wall_panels
                if w["normal_axis"] == along
                and abs(w["bounds"][along][0] - edge) < 0.02
                and w["bounds"][ax][0] - 0.02 <= center <= w["bounds"][ax][1] + 0.02
                and w["bounds"][2][0] <= box[2][0] + 0.02
                and w["bounds"][2][1] >= box[2][1] - 0.02
            ]
            if not joins:
                continue
            extended = round(edge + (-1 if side == 0 else 1) * depth / 2, 3)
            changes[side] = extended
            sample = [sum(a) / 2 for a in box]
            sample[ax] += n[ax] * depth / 2
            sample[along] = (edge + extended) / 2
            self.wall_seams.append(
                {
                    "source_object": source,
                    "original_bounds": box,
                    "normal_axis": ax,
                    "along_axis": along,
                    "side": side,
                    "original_edge": edge,
                    "extended_edge": extended,
                    "join_sources": sorted({w["source_object"] for w in joins}),
                    "bridge_sample": sample,
                    "front_normal": n,
                }
            )
        result = []
        for p in poly:
            q = list(p)
            side = 0 if abs(p[along] - box[along][0]) < 0.01 else 1
            if side in changes:
                q[along] = changes[side]
            result.append(tuple(q))
        return result

    def prism(self, poly, n, tex, axes, depth=2.0, source=None, double_sided=False):
        if len(poly) < 3:
            return None
        if source is not None:
            poly = self.seal_wall_endpoints(poly, n, depth, source)
        # Unity 的墙只有一张皮，背面往往还贴了反向的另一张。
        # 两边各长出一半厚度，正反面才能在同一块 BSP 上合起来。
        if abs(n[2]) < 0.01:
            poly = [add(p, mul(n, depth / 2)) for p in poly]
        lines = [
            brush_face(n, poly[0], tex, axes),
            brush_face(
                mul(n, -1),
                sub(poly[0], mul(n, depth)),
                tex if double_sided else "NULL",
                axes if double_sided else None,
            ),
        ]
        for a, b in zip(poly, poly[1:] + poly[:1]):
            edge = sub(b, a)
            if length(edge) < 0.01:
                continue
            sn = norm(cross(edge, n))
            textured = source is not None and abs(sn[2]) < 0.01
            lines.append(
                brush_face(
                    sn, a, tex if textured else "NULL", cap_axes(sn, axes, a) if textured else None
                )
            )
        return brush(lines)

    def mesh_brushes(self, verts, normals, uvs, tris, mat, depth=2.0, source=None, double_sided=False):
        output = []
        texture = mat["texture"]["name"]
        for group in components(tris, verts):
            planes = group_by_plane(group, verts, normals)
            if is_convex_solid(planes, group, verts):
                output.append(solid_brush(planes, verts, uvs, mat))
                continue

            # 这片模型没有围成凸体。把能合并的三角形拼好，再给每块面补上厚度。
            for faces in planes.values():
                normal = faces[0][1]
                triangles = [triangle for triangle, _ in faces]
                for patch in components(triangles, verts):
                    for polygon, triangle in patch_polygons(patch, verts, normal):
                        a, b, c = polygon[:3]
                        if dot(cross(sub(b, a), sub(c, a)), normal) < 0:
                            polygon.reverse()
                        axes = uv_axes([verts[i] for i in triangle], [uvs[i] for i in triangle], mat)
                        solid = self.prism(polygon, normal, texture, axes, depth, source, double_sided)
                        if solid:
                            output.append(solid)
        return output

    def renderer_geometry(self, object_id, renderer, mesh_filter):
        # 静态批处理已经烘好了顶点，只取这个物件那几段子网格，别再把整栋楼搬一遍。
        mesh, data, triangles = self.mesh(mesh_filter.m_Mesh)
        batch = renderer.m_StaticBatchInfo
        batched = batch.subMeshCount > 0
        root = renderer.m_StaticBatchRoot.m_PathID if batched else self.transform_ids[object_id]
        key = (asset_key(mesh_filter.m_Mesh), root)
        if key not in self.world_meshes:
            matrix = self.world_matrix(root)
            self.world_meshes[key] = (
                [self.to_gold(transform_point(matrix, p)) for p in data.m_Vertices],
                [gold_normal(transform_normal(matrix, n)) for n in data.m_Normals],
            )
        vertices, normals = self.world_meshes[key]
        start = batch.firstSubMesh if batched else 0
        count = batch.subMeshCount if batched else len(triangles)
        return mesh, data, triangles, vertices, normals, start, count

    def landmarks(self):
        sprite_records = []
        # 道具和人物要用到原来的锚点。直接拿图片中心当脚底，巴迪又得顶到天花板。
        landmarks = []
        for g in self.objects:
            name = self.objects[g].m_Name
            if g in self.transform_ids and (
                name in ["Player", "Baldi", "ExitTrigger", "Main Camera"]
                or (name.endswith("Notebook") and not name.startswith("Notebooks"))
            ):
                rec = {
                    "id": g,
                    "name": name,
                    "unity": self.position(g),
                    "gold": self.to_gold(self.position(g)),
                    "active": self.active(g),
                    "ancestry": self.ancestry(g),
                }
                if "BoxCollider" in self.components[g]:
                    rec["collider"] = self.components[g]["BoxCollider"][0].parse_as_dict()
                landmarks.append(rec)
        for g, cs in self.components.items():
            if "SpriteRenderer" not in cs:
                continue
            sr = cs["SpriteRenderer"][1]
            if not sr.m_Sprite.m_PathID:
                continue
            try:
                sp = sr.m_Sprite.deref_parse_as_object()
                im = sp.image
                wm = self.world_matrix(self.transform_ids[g])
                width = sp.m_Rect.width / sp.m_PixelsToUnits
                hei = sp.m_Rect.height / sp.m_PixelsToUnits
                rec = {
                    "id": g,
                    "name": self.objects[g].m_Name,
                    "active": self.active(g),
                    "enabled": bool(sr.m_Enabled),
                    "sprite_name": sp.m_Name,
                    "sprite_key": asset_key(sr.m_Sprite),
                    "image_size": im.size,
                    "unity": self.position(g),
                    "gold": self.to_gold(self.position(g)),
                    "world_width": length(transform_direction(wm, (width, 0, 0))) * self.scale,
                    "world_height": length(transform_direction(wm, (0, hei, 0))) * self.scale,
                    "transform": wm,
                    "ancestry": self.ancestry(g),
                    "pivot": [sp.m_Pivot.x, sp.m_Pivot.y],
                }
                sprite_records.append(rec)
            except Exception as ex:
                self.omitted.append({"sprite": g, "error": str(ex)})

        return landmarks, sprite_records

    def decorations(self, sprite_records):
        # 盆栽可以跟着镜头转，出口牌子得老老实实挂在墙上。
        static_entities = []
        static_names = {
            "Plant": "plant",
            "papers": "papers",
            "food": "food",
            "Notebooks": "notebooks",
            "pencils": "pencils",
            "Globe": "globe",
        }
        for rec in sprite_records:
            if not rec["active"] or not rec["enabled"] or "Environment" not in rec["ancestry"]:
                continue
            if rec["sprite_name"] not in static_names and rec["sprite_name"] != "ExitSign":
                continue
            wm = rec["transform"]
            sr = self.components[rec["id"]]["SpriteRenderer"][1]
            sp = sr.m_Sprite.deref_parse_as_object()
            width = sp.m_Rect.width / sp.m_PixelsToUnits
            hei = sp.m_Rect.height / sp.m_PixelsToUnits
            px, py = rec["pivot"]
            center = self.to_gold(transform_point(wm, ((0.5 - px) * width, (0.5 - py) * hei, 0)))
            if rec["sprite_name"] in static_names:
                static_entities.append(
                    entity(
                        {
                            "classname": "env_sprite",
                            "origin": fmt(center),
                            "model": "sprites/baldi_original/static_"
                            + static_names[rec["sprite_name"]]
                            + ".spr",
                            "scale": "%.6f" % (rec["world_height"] / rec["image_size"][1]),
                            "rendermode": "4",
                            "renderamt": "255",
                            "spawnflags": "1",
                            "framerate": "0",
                        }
                    )
                )
            else:
                ps = [
                    self.to_gold(transform_point(wm, p))
                    for p in [
                        (-px * width, -py * hei, 0),
                        ((1 - px) * width, -py * hei, 0),
                        ((1 - px) * width, (1 - py) * hei, 0),
                        (-px * width, (1 - py) * hei, 0),
                    ]
                ]
                ns = [gold_normal(transform_normal(wm, (0, 0, -1)))] * 4
                uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
                tx = self.texture(sp.image, ("original_sprite", rec["sprite_key"]), sp.m_Name)
                mat = {"texture": tx, "scale": (1, 1), "offset": (0, 0)}
                bs = self.mesh_brushes(ps, ns, uv, [(0, 1, 2), (0, 2, 3)], mat, 0.1)
                static_entities.append(
                    entity(
                        {
                            "classname": "func_illusionary",
                            "rendermode": "4",
                            "renderamt": "255",
                            "skin": "-1",
                        },
                        bs,
                    )
                )

        return static_entities


def load_school():
    """几个导出脚本用同一组参数。只读场景，是否生成地图交给调用方。"""
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default="work/baldi-original/BALDI_Data")
    ap.add_argument("--out", default="work/original-map")
    ap.add_argument("--libs", default="work/python-libs")
    ap.add_argument("--scale", type=float, default=12.8)
    args = ap.parse_args()
    sys.path.insert(0, str(pathlib.Path(args.libs).resolve()))
    import UnityPy

    print("Loading original Unity files", flush=True)
    env = UnityPy.load(str(pathlib.Path(args.data).resolve()))
    scene = next(a for f, a in env.files.items() if f.replace("\\", "/").endswith("/level2"))
    return Level(
        env, scene, pathlib.Path(args.out).resolve(), args.scale, offset=(5.0, 0.0, 165.0), school=True
    )
