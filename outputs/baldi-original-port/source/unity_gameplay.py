"""按 Assembly-CSharp.dll 的字段表读 MonoBehaviour。

一个字段读歪，后面整串坐标都得跟着跑。每个组件都要刚好读到末尾。
"""

import json
import pathlib
import struct

from UnityPy.classes.PPtr import PPtr

FIELD_METADATA = pathlib.Path(__file__).with_name("original-script-fields.json")
ORIGINAL_FIELDS = json.loads(FIELD_METADATA.read_text("utf8"))


def parse_script(reader, reference):
    base = reader.parse_as_object(check_read=False)
    script = base.m_Script.deref_parse_as_object().m_Name
    if script not in ORIGINAL_FIELDS["types"]:
        raise ValueError("Missing original field metadata " + script)
    fields = [(f["type"], f["name"]) for f in ORIGINAL_FIELDS["types"][script]]
    # 名称是变长的 UTF-8 字节串。跳过对象头之后，下一项从 4 字节边界读。
    raw = reader.get_raw_data()
    offset = (32 + len(base.m_Name.encode("utf8")) + 3) & ~3

    def read(kind):
        nonlocal offset
        if kind.endswith("[]"):
            count = struct.unpack_from("<i", raw, offset)[0]
            offset += 4
            if not 0 <= count <= 100000:
                raise ValueError("Invalid array count")
            return [read(kind[:-2]) for _ in range(count)]
        if kind in ["float", "int", "uint"]:
            result = struct.unpack_from(
                "<" + {"float": "f", "int": "i", "uint": "I"}[kind], raw, offset
            )[0]
            offset += 4
            return result
        if kind == "bool":
            result = bool(raw[offset])
            offset = (offset + 4) & ~3
            return result
        if kind == "string":
            size = struct.unpack_from("<i", raw, offset)[0]
            offset += 4
            result = raw[offset : offset + size].decode("utf8")
            offset = (offset + size + 3) & ~3
            return result
        if kind in ["Vector2", "Vector3", "Vector4", "Quaternion", "Color"]:
            count = {"Vector2": 2, "Vector3": 3, "Vector4": 4, "Quaternion": 4, "Color": 4}[kind]
            result = struct.unpack_from("<" + "f" * count, raw, offset)
            offset += 4 * count
            return result
        # 引用里先放资源文件号，再放对象编号。不同文件可以有同号对象。
        file_id, path_id = struct.unpack_from("<iq", raw, offset)
        offset += 12
        result = {"file": file_id, "path": path_id, "declared_type": kind}
        if path_id:
            try:
                target = PPtr(m_FileID=file_id, m_PathID=path_id, assetsfile=reader.assets_file).deref()
                data = target.parse_as_object(check_read=False)
                result.update(type=target.type.name, name=getattr(data, "m_Name", None))
                if hasattr(data, "m_GameObject"):
                    result["game_object"] = data.m_GameObject.m_PathID
                if target.type.name == "GameObject":
                    result["game_object"] = target.path_id
            except Exception as error:
                result["resolve_error"] = str(error)
        return result

    data = {name: read(kind) for kind, name in fields}
    if offset != len(raw):
        raise ValueError("%s read %d/%d bytes" % (script, offset, len(raw)))
    return {
        "script": script,
        "id": reader.path_id,
        "game_object": base.m_GameObject.m_PathID,
        "enabled": bool(base.m_Enabled),
        "fields": data,
        "payload_bytes": len(raw),
        "parsed_bytes": offset,
        "declarations": str(FIELD_METADATA),
    }


def read_scripts(scene, reference, selected=None):
    result = []
    errors = []
    for r in scene.objects.values():
        if r.type.name != "MonoBehaviour":
            continue
        try:
            base = r.parse_as_object(check_read=False)
            name = base.m_Script.deref_parse_as_object().m_Name
            if selected is not None and name not in selected:
                continue
            result.append(parse_script(r, reference))
        except Exception as error:
            if selected is None or "name" in locals() and name in selected:
                errors.append(
                    {
                        "id": r.path_id,
                        "script": name if "name" in locals() else None,
                        "error": str(error),
                    }
                )
    return result, errors


def field_pointer(scene, field):
    return PPtr(m_FileID=field["file"], m_PathID=field["path"], assetsfile=scene)
