"""Genera Content/Meshes/Cubo.gltf y .bin: un cubo de un metro centrado en el origen (etapa 14A).

Con él se construyen los niveles de las plantillas de proyecto: cada bloque es este cubo estirado. Mide un
metro justo para que la escala del actor sea su tamaño en metros. Uso:  python tools/generar_cubo_gltf.py
"""

import json
import os
import struct

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Meshes")


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


positions, normals, uvs, indices = [], [], [], []
for axis in range(3):
    for sign in (1.0, -1.0):
        n = tuple(sign if i == axis else 0.0 for i in range(3))
        u = tuple(1.0 if i == (axis + 1) % 3 else 0.0 for i in range(3))
        v = cross(n, u)  # u, v y n a derechas: los triángulos quedan en sentido antihorario desde fuera
        first = len(positions)
        for s, t in ((0, 0), (1, 0), (1, 1), (0, 1)):
            positions.append(tuple(0.5 * (n[i] + (2 * s - 1) * u[i] + (2 * t - 1) * v[i]) for i in range(3)))
            normals.append(n)
            uvs.append((float(s), float(t)))
        indices += [first, first + 1, first + 2, first, first + 2, first + 3]

chunks = [
    b"".join(struct.pack("<3f", *p) for p in positions),
    b"".join(struct.pack("<3f", *n) for n in normals),
    b"".join(struct.pack("<2f", *t) for t in uvs),
    struct.pack("<%dH" % len(indices), *indices),
]
views, offset = [], 0
for number, chunk in enumerate(chunks):
    views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(chunk), "target": 34963 if number == 3 else 34962})
    offset += len(chunk)

gltf = {
    "asset": {"version": "2.0", "generator": "generar_cubo_gltf.py"},
    "scene": 0,
    "scenes": [{"nodes": [0]}],
    "nodes": [{"name": "Cubo", "mesh": 0}],
    "meshes": [{"name": "Cubo", "primitives": [{
        "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
    "materials": [{"name": "Piedra", "pbrMetallicRoughness": {
        "baseColorFactor": [0.55, 0.52, 0.47, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.9}}],
    "buffers": [{"uri": "Cubo.bin", "byteLength": offset}],
    "bufferViews": views,
    "accessors": [
        {"bufferView": 0, "componentType": 5126, "count": len(positions), "type": "VEC3", "min": [-0.5] * 3, "max": [0.5] * 3},
        {"bufferView": 1, "componentType": 5126, "count": len(normals), "type": "VEC3"},
        {"bufferView": 2, "componentType": 5126, "count": len(uvs), "type": "VEC2"},
        {"bufferView": 3, "componentType": 5123, "count": len(indices), "type": "SCALAR"},
    ],
}
with open(os.path.join(OUT_DIR, "Cubo.bin"), "wb") as out:
    out.write(b"".join(chunks))
with open(os.path.join(OUT_DIR, "Cubo.gltf"), "w", encoding="utf-8", newline="\n") as out:
    json.dump(gltf, out, indent=2, ensure_ascii=False)
    out.write("\n")
