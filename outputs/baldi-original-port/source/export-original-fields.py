"""按程序集里的声明顺序导出 Unity 字段，供 unity_gameplay.py 逐个读取。"""

import argparse
import hashlib
import json
import pathlib
import sys

ap = argparse.ArgumentParser()
ap.add_argument("--data", default="work/baldi-original/BALDI_Data")
ap.add_argument("--libs", default="work/python-libs")
ap.add_argument("--out", default=str(pathlib.Path(__file__).with_name("original-script-fields.json")))
args = ap.parse_args()
sys.path.insert(0, str(pathlib.Path(args.libs).resolve()))
import dnfile

source = pathlib.Path(args.data) / "Managed/Assembly-CSharp.dll"
pe = dnfile.dnPE(str(source))
refs = pe.net.mdtables.TypeRef.rows
defs = pe.net.mdtables.TypeDef.rows


# 看首字节的高位，决定这个压缩整数占 1、2 还是 4 个字节。
def read_compressed_int(data, offset):
    b = data[offset]
    if b < 128:
        return b, offset + 1
    if b < 192:
        return ((b & 63) << 8) | data[offset + 1], offset + 2
    return ((b & 31) << 24) | (data[offset + 1] << 16) | (data[offset + 2] << 8) | data[
        offset + 3
    ], offset + 4


def read_type_name(data, offset=1):
    code = data[offset]
    offset += 1
    primitive = {
        2: "bool",
        3: "char",
        4: "sbyte",
        5: "byte",
        6: "short",
        7: "ushort",
        8: "int",
        9: "uint",
        10: "long",
        11: "ulong",
        12: "float",
        13: "double",
        14: "string",
        28: "UnityEngine.Object",
    }
    if code in primitive:
        return primitive[code], offset
    if code == 29:
        name, offset = read_type_name(data, offset)
        return name + "[]", offset
    if code in [17, 18]:
        coded_index, offset = read_compressed_int(data, offset)
        tag = coded_index & 3
        row = (defs if tag == 0 else refs)[(coded_index >> 2) - 1]
        return str(row.TypeName), offset
    raise ValueError("Unsupported signature " + data.hex())


# 除了公开字段，贴了 SerializeField 的私有字段也要算上。
serialized_fields = set()
for attribute in pe.net.mdtables.CustomAttribute.rows:
    try:
        if attribute.Parent.table.name != "Field":
            continue
        constructor = attribute.Type.row
        if str(constructor.Class.row.TypeName) == "SerializeField":
            serialized_fields.add(attribute.Parent.row_index)
    except (AttributeError, TypeError):
        pass
result = {}
for definition in defs:
    name = str(definition.TypeName)
    if not name.endswith("Script") and name != "Billboard":
        continue
    fields = []
    for ref in definition.FieldList:
        field = ref.row
        if field.Flags.fdStatic or field.Flags.fdLiteral or field.Flags.fdNotSerialized:
            continue
        if not field.Flags.fdPublic and ref.row_index not in serialized_fields:
            continue
        field_type, end = read_type_name(field.Signature.value)
        if end != len(field.Signature.value):
            raise ValueError("Remaining type signature " + str(field.Name))
        fields.append(
            {
                "name": str(field.Name),
                "type": field_type,
                "public": field.Flags.fdPublic,
                "serialize_field": ref.row_index in serialized_fields,
            }
        )
    result[name] = fields
out = {
    "source": str(source),
    "assembly_sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
    "types": result,
}
pathlib.Path(args.out).write_text(json.dumps(out, indent=2), encoding="utf8")
print("Exported official fields:", len(result), "types; assembly SHA256", out["assembly_sha256"])
