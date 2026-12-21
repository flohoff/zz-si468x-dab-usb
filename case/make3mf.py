#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Export lid + light pipes as one PrusaSlicer object with two parts."""
import re
import subprocess
import tempfile
import zipfile
from pathlib import Path

SCAD = Path(__file__).with_name("case.scad")
OUT = SCAD.with_name("lid.3mf")
PARTS = [("lid", 1), ("light", 2)]  # (part, extruder)

TYPES = """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
 <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
 <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
</Types>
"""
RELS = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
 <Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
</Relationships>
"""


def export(part, tmp):
    stl = Path(tmp, part + ".stl")
    subprocess.run(
        ["openscad", "-D", f'part="{part}"', "-o", stl, SCAD], check=True
    )
    v = re.findall(r"vertex\s+(\S+)\s+(\S+)\s+(\S+)", stl.read_text())
    return [v[i : i + 3] for i in range(0, len(v), 3)]


def main():
    verts, tris, volumes = {}, [], []
    with tempfile.TemporaryDirectory() as tmp:
        for part, extruder in PARTS:
            first = len(tris)
            for tri in export(part, tmp):
                tris.append([verts.setdefault((part, p), len(verts)) for p in tri])
            volumes.append(
                f'  <volume firstid="{first}" lastid="{len(tris) - 1}">\n'
                f'   <metadata type="volume" key="name" value="{part}"/>\n'
                f'   <metadata type="volume" key="volume_type" value="ModelPart"/>\n'
                f'   <metadata type="volume" key="extruder" value="{extruder}"/>\n'
                f"  </volume>\n"
            )

    model = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<model unit="millimeter" '
        'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">\n'
        '<resources><object id="1" type="model"><mesh><vertices>\n'
        + "".join(f'<vertex x="{x}" y="{y}" z="{z}"/>\n' for _, (x, y, z) in verts)
        + "</vertices><triangles>\n"
        + "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>\n' for a, b, c in tris)
        + "</triangles></mesh></object></resources>\n"
        '<build><item objectid="1"/></build>\n</model>\n'
    )
    config = (
        '<?xml version="1.0" encoding="UTF-8"?>\n<config>\n'
        ' <object id="1" instances_count="1">\n'
        '  <metadata type="object" key="name" value="lid"/>\n'
        + "".join(volumes)
        + " </object>\n</config>\n"
    )

    with zipfile.ZipFile(OUT, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", TYPES)
        z.writestr("_rels/.rels", RELS)
        z.writestr("3D/3dmodel.model", model)
        z.writestr("Metadata/Slic3r_PE_model.config", config)
    print(OUT)


if __name__ == "__main__":
    main()
