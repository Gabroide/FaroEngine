"""Genera Content/Meshes/Muestra.gltf: un faro con textura, para la etapa 04B.

Por qué un script y no un modelo descargado: así el contenido de prueba es nuestro (sin licencias
de terceros), reproducible y pequeño. Escribe tres archivos:
  - Muestra.gltf       descripción glTF 2.0 (JSON)
  - Muestra.bin        búfer binario con posiciones, normales, UV e índices
  - Muestra_Torre.png  textura de franjas rojas y blancas con ventanas (PNG sin dependencias)

Tres materiales, para probar secciones e instancias de material:
  Torre     textura de color base, no metálica, rugosa
  Linterna  color amarillo con emisión (la luz del faro)
  Cubierta  rojo oscuro metálico y algo pulido

Convención glTF: metros, +Y arriba, la parte delantera del modelo mira a +Z, triángulos en sentido
antihorario vistos desde fuera. Uso:  python tools/generar_muestra_gltf.py
"""

import json
import math
import os
import struct
import zlib

SEGMENTS = 32
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Meshes")


def write_png(path, width, height, pixels):
    """pixels: lista de filas, cada fila una lista de (r, g, b, a)."""
    raw = bytearray()
    for row in pixels:
        raw.append(0)  # filtro "ninguno" en cada fila
        for r, g, b, a in row:
            raw += bytes((r, g, b, a))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)  # RGBA de 8 bits
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", header))
        f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        f.write(chunk(b"IEND", b""))


def tower_texture(width=128, height=256, bands=6):
    red = (196, 36, 40, 255)
    white = (242, 240, 232, 255)
    window = (40, 52, 70, 255)
    rows = []
    for y in range(height):
        band = y * bands // height
        row = []
        for x in range(width):
            color = red if band % 2 == 0 else white
            # Una ventana en cada franja blanca, centrada en la cara delantera (u = 0 y u = 1).
            local_y = (y * bands % height) / height
            in_window_x = x < width // 16 or x >= width - width // 16
            if band % 2 == 1 and in_window_x and 0.3 < local_y < 0.7:
                color = window
            row.append(color)
        rows.append(row)
    return rows


class Builder:
    def __init__(self):
        self.positions, self.normals, self.uvs, self.indices = [], [], [], []

    def vertex(self, p, n, uv):
        self.positions.append(p)
        self.normals.append(n)
        self.uvs.append(uv)
        return len(self.positions) - 1

    def triangle(self, a, b, c, outward):
        """Añade el triángulo con el orden antihorario visto desde fuera (comprobado, no supuesto)."""
        pa, pb, pc = self.positions[a], self.positions[b], self.positions[c]
        e1 = [pb[i] - pa[i] for i in range(3)]
        e2 = [pc[i] - pa[i] for i in range(3)]
        cross = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
        if sum(cross[i] * outward[i] for i in range(3)) < 0:
            b, c = c, b
        self.indices += [a, b, c]

    def frustum(self, y0, y1, r0, r1, v0, v1):
        """Tronco de cono (pared lateral) con UV: u alrededor, v de v0 (abajo) a v1 (arriba)."""
        slope = (r0 - r1) / (y1 - y0)
        base = len(self.positions)
        for i in range(SEGMENTS + 1):  # la costura repite el primer anillo con u = 1
            t = i / SEGMENTS
            theta = t * 2 * math.pi
            s, c = math.sin(theta), math.cos(theta)
            length = math.sqrt(1 + slope * slope)
            n = (s / length, slope / length, c / length)
            self.vertex((r0 * s, y0, r0 * c), n, (t, v0))
            self.vertex((r1 * s, y1, r1 * c), n, (t, v1))
        for i in range(SEGMENTS):
            b0, t0, b1, t1 = base + 2 * i, base + 2 * i + 1, base + 2 * i + 2, base + 2 * i + 3
            mid = (math.sin((i + 0.5) / SEGMENTS * 2 * math.pi), 0, math.cos((i + 0.5) / SEGMENTS * 2 * math.pi))
            self.triangle(b0, b1, t1, mid)
            self.triangle(b0, t1, t0, mid)

    def disc(self, y, r_outer, r_inner, up, uv):
        """Tapa horizontal (anillo si r_inner > 0) mirando hacia arriba (up=1) o abajo (up=-1)."""
        n = (0.0, float(up), 0.0)
        base = len(self.positions)
        for i in range(SEGMENTS + 1):
            theta = i / SEGMENTS * 2 * math.pi
            s, c = math.sin(theta), math.cos(theta)
            self.vertex((r_outer * s, y, r_outer * c), n, uv)
            self.vertex((r_inner * s, y, r_inner * c), n, uv)
        for i in range(SEGMENTS):
            o0, i0, o1, i1 = base + 2 * i, base + 2 * i + 1, base + 2 * i + 2, base + 2 * i + 3
            self.triangle(o0, o1, i1, n)
            if r_inner > 0:
                self.triangle(o0, i1, i0, n)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    sections = []  # (primer índice, número de índices, material)

    b = Builder()
    start = len(b.indices)
    b.frustum(0.0, 2.0, 0.5, 0.36, 1.0, 0.0)  # torre: toda la textura (v = 0 arriba en glTF)
    b.disc(0.0, 0.5, 0.0, -1, (0.5, 0.99))     # base (franja roja inferior)
    b.disc(2.0, 0.42, 0.0, 1, (0.5, 0.01))     # balcón (franja roja superior)
    sections.append((start, len(b.indices) - start, 0))

    start = len(b.indices)
    b.frustum(2.0, 2.35, 0.28, 0.28, 1.0, 0.0)  # linterna
    sections.append((start, len(b.indices) - start, 1))

    start = len(b.indices)
    b.frustum(2.35, 2.75, 0.4, 0.02, 1.0, 0.0)  # cubierta cónica
    b.disc(2.35, 0.4, 0.28, -1, (0.5, 0.5))     # alero visto desde abajo
    sections.append((start, len(b.indices) - start, 2))

    blob = bytearray()

    def align():
        while len(blob) % 4:
            blob.append(0)

    pos_offset = len(blob)
    for p in b.positions:
        blob += struct.pack("<3f", *p)
    nrm_offset = len(blob)
    for n in b.normals:
        blob += struct.pack("<3f", *n)
    uv_offset = len(blob)
    for uv in b.uvs:
        blob += struct.pack("<2f", *uv)
    idx_offset = len(blob)
    for i in b.indices:
        blob += struct.pack("<H", i)
    align()

    count = len(b.positions)
    mins = [min(p[i] for p in b.positions) for i in range(3)]
    maxs = [max(p[i] for p in b.positions) for i in range(3)]
    gltf = {
        "asset": {"version": "2.0", "generator": "FaroEngine tools/generar_muestra_gltf.py"},
        "scene": 0,
        "scenes": [{"name": "Muestra", "nodes": [0]}],
        "nodes": [{"name": "Faro", "mesh": 0}],
        "buffers": [{"uri": "Muestra.bin", "byteLength": len(blob)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": pos_offset, "byteLength": count * 12, "target": 34962},
            {"buffer": 0, "byteOffset": nrm_offset, "byteLength": count * 12, "target": 34962},
            {"buffer": 0, "byteOffset": uv_offset, "byteLength": count * 8, "target": 34962},
            {"buffer": 0, "byteOffset": idx_offset, "byteLength": len(b.indices) * 2, "target": 34963},
        ],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": count, "type": "VEC3", "min": mins, "max": maxs},
            {"bufferView": 1, "componentType": 5126, "count": count, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": count, "type": "VEC2"},
        ],
        "meshes": [{"name": "Faro", "primitives": []}],
        "materials": [
            {"name": "Torre", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0, "roughnessFactor": 0.75}},
            {"name": "Linterna", "pbrMetallicRoughness": {"baseColorFactor": [1.0, 0.86, 0.35, 1.0], "metallicFactor": 0.0,
                                                          "roughnessFactor": 0.2}, "emissiveFactor": [0.55, 0.45, 0.12]},
            {"name": "Cubierta", "pbrMetallicRoughness": {"baseColorFactor": [0.45, 0.08, 0.08, 1.0], "metallicFactor": 0.8,
                                                          "roughnessFactor": 0.35}},
        ],
        "textures": [{"source": 0, "sampler": 0}],
        "images": [{"uri": "Muestra_Torre.png"}],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 33071}],
    }
    for first, length, material in sections:
        gltf["accessors"].append({"bufferView": 3, "byteOffset": first * 2, "componentType": 5123, "count": length, "type": "SCALAR"})
        gltf["meshes"][0]["primitives"].append(
            {"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": len(gltf["accessors"]) - 1, "material": material})

    with open(os.path.join(OUT_DIR, "Muestra.bin"), "wb") as f:
        f.write(blob)
    with open(os.path.join(OUT_DIR, "Muestra.gltf"), "w", encoding="utf-8") as f:
        json.dump(gltf, f, indent=1)
    write_png(os.path.join(OUT_DIR, "Muestra_Torre.png"), 128, 256, tower_texture())
    print(f"Muestra.gltf: {count} vértices, {len(b.indices) // 3} triángulos, {len(sections)} secciones.")


if __name__ == "__main__":
    main()
