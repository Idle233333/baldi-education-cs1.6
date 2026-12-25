"""这几个物件在学校里容易丢贴图，先顺着材质引用找找看。"""

import pathlib
import sys

sys.path.insert(
    0, str(pathlib.Path(__file__).resolve().parents[1] / "outputs/baldi-original-port/source")
)
from level_geometry import load_school

level = load_school()
for g in [28, 69, 212, 96, 140]:
    r = level.components[g].get("MeshRenderer")
    if r:
        print("OBJECT", g, level.objects[g].m_Name)
        for ptr in r[1].m_Materials:
            print(ptr.deref().parse_as_dict())
