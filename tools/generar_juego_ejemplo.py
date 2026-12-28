"""Genera las mallas y los sonidos de Samples/LaLuzDelFaro (etapa 15C).

Todo sale de aquí para que el ejemplo no dependa de archivos de otros ni de sus licencias. El nivel no: ese se
abre y se cambia con el editor, como el de cualquier proyecto. Los sonidos hay que reimportarlos después en el
editor (Content Browser), que es quien escribe los .fasset.json.

Uso:  python tools/generar_juego_ejemplo.py
"""

import json
import math
import os
import random
import struct
import wave

CONTENT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Samples", "LaLuzDelFaro", "Content")
RATE = 22050

# --- Mallas -------------------------------------------------------------------------------------
# glTF: metros, Y arriba. Cada pieza es (color, vértices, normales, índices).

WHITE, RED, DARK = (0.85, 0.84, 0.8), (0.65, 0.08, 0.06), (0.09, 0.09, 0.1)
YELLOW, GOLD, WOOD = (0.9, 0.6, 0.05), (0.95, 0.7, 0.2), (0.33, 0.2, 0.1)


def box(color, center, size):
    positions, normals, indices = [], [], []
    for axis in range(3):
        for sign in (1.0, -1.0):
            n = [sign if i == axis else 0.0 for i in range(3)]
            u = [1.0 if i == (axis + 1) % 3 else 0.0 for i in range(3)]
            v = (n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0])
            first = len(positions)
            for s, t in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                positions.append(tuple(center[i] + 0.5 * size[i] * (n[i] + s * u[i] + t * v[i]) for i in range(3)))
                normals.append(tuple(n))
            indices += [first, first + 1, first + 2, first, first + 2, first + 3]
    return color, positions, normals, indices


def tube(color, bottom, top, radius_bottom, radius_top, sides=24):
    """Tronco de cono vertical con sus dos tapas."""
    positions, normals, indices = [], [], []
    slope = (radius_bottom - radius_top) / (top - bottom)
    length = math.hypot(1.0, slope)
    for i in range(sides + 1):
        c, s = math.cos(2 * math.pi * i / sides), math.sin(2 * math.pi * i / sides)
        for y, r in ((bottom, radius_bottom), (top, radius_top)):
            positions.append((r * c, y, r * s))
            normals.append((c / length, slope / length, s / length))
    for i in range(sides):
        a = 2 * i
        indices += [a, a + 1, a + 2, a + 2, a + 1, a + 3]
    for y, r, up in ((bottom, radius_bottom, -1.0), (top, radius_top, 1.0)):
        center = len(positions)
        positions.append((0.0, y, 0.0))
        normals.append((0.0, up, 0.0))
        for i in range(sides + 1):
            angle = -up * 2 * math.pi * i / sides  # antihorario visto desde fuera
            positions.append((r * math.cos(angle), y, r * math.sin(angle)))
            normals.append((0.0, up, 0.0))
        for i in range(sides):
            indices += [center, center + 1 + i, center + 2 + i]
    return color, positions, normals, indices


def write_mesh(name, parts):
    folder = os.path.join(CONTENT, "Mallas")
    os.makedirs(folder, exist_ok=True)
    data, views, accessors, primitives, materials = b"", [], [], [], []

    def add(chunk, target, accessor):
        nonlocal data
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(chunk), "target": target})
        accessors.append(dict(accessor, bufferView=len(views) - 1))
        data += chunk + b"\0" * (-len(chunk) % 4)
        return len(accessors) - 1

    for color, positions, normals, indices in parts:
        limits = {"min": [min(p[i] for p in positions) for i in range(3)], "max": [max(p[i] for p in positions) for i in range(3)]}
        # Las cotas tienen que ser las de los datos guardados, que son de 32 bits.
        limits = {k: list(struct.unpack("<3f", struct.pack("<3f", *v))) for k, v in limits.items()}
        count = {"componentType": 5126, "count": len(positions)}
        primitives.append({
            "attributes": {
                "POSITION": add(b"".join(struct.pack("<3f", *p) for p in positions), 34962, dict(count, type="VEC3", **limits)),
                "NORMAL": add(b"".join(struct.pack("<3f", *n) for n in normals), 34962, dict(count, type="VEC3")),
                "TEXCOORD_0": add(b"\0" * 8 * len(positions), 34962, dict(count, type="VEC2")),
            },
            "indices": add(struct.pack("<%dH" % len(indices), *indices), 34963,
                           {"componentType": 5123, "count": len(indices), "type": "SCALAR"}),
            "material": len(materials),
        })
        materials.append({"name": "Color%d" % len(materials), "pbrMetallicRoughness": {
            "baseColorFactor": list(color) + [1.0], "metallicFactor": 0.0, "roughnessFactor": 0.85}})
    gltf = {
        "asset": {"version": "2.0", "generator": "generar_juego_ejemplo.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": name, "mesh": 0}],
        "meshes": [{"name": name, "primitives": primitives}], "materials": materials,
        "buffers": [{"uri": name + ".bin", "byteLength": len(data)}], "bufferViews": views, "accessors": accessors,
    }
    with open(os.path.join(folder, name + ".bin"), "wb") as out:
        out.write(data)
    with open(os.path.join(folder, name + ".gltf"), "w", encoding="utf-8", newline="\n") as out:
        json.dump(gltf, out, indent=1, ensure_ascii=False)
        out.write("\n")


# Cubos de un metro: el nivel los estira. Cada material se distingue también por el nombre del objeto, no solo por el color.
for name, color in (("Madera", WOOD), ("Cal", WHITE), ("Roca", (0.3, 0.32, 0.35)), ("Ladrillo", (0.42, 0.16, 0.1))):
    write_mesh(name, [box(color, (0, 0, 0), (1, 1, 1))])

# El faro, de nueve metros y medio, con la base en el origen. Las franjas claras y oscuras se ven también sin color.
bands = [tube(RED if i % 2 else WHITE, 1.4 * i, 1.4 * (i + 1), 1.45 - 0.1 * i, 1.35 - 0.1 * i) for i in range(5)]
write_mesh("Faro", bands + [tube(DARK, 7.0, 7.2, 1.3, 1.3), tube(YELLOW, 7.2, 8.5, 0.6, 0.6), tube(DARK, 8.5, 9.5, 1.0, 0.05)])

# Lo que se busca: grande y sobre un pie oscuro, para verlo de lejos.
FOOT = tube(DARK, 0.0, 0.6, 0.3, 0.3)
write_mesh("Bidon", [FOOT, tube(YELLOW, 0.6, 1.4, 0.35, 0.35), tube(DARK, 1.4, 1.5, 0.1, 0.1)])
write_mesh("Cerillas", [FOOT, box(RED, (0, 0.8, 0), (0.7, 0.35, 0.45)), box(WHITE, (0, 1.05, 0), (0.6, 0.15, 0.1))])
write_mesh("Llave", [FOOT, box(GOLD, (0, 1.0, 0), (0.12, 0.8, 0.12)), box(GOLD, (0, 1.45, 0), (0.45, 0.3, 0.12)),
                     box(GOLD, (0.15, 0.7, 0), (0.25, 0.1, 0.12))])
write_mesh("Lampara", [FOOT, tube(WHITE, 0.6, 1.3, 0.3, 0.3), tube(DARK, 1.3, 1.6, 0.4, 0.05)])


# --- Sonidos ------------------------------------------------------------------------------------
# De un canal, porque se sitúan en 3D. Los tres se repiten sin que se note el corte.

def noise(seconds, smooth, seed):
    """Ruido suavizado y circular: el final enlaza con el principio."""
    rng = random.Random(seed)
    raw = [rng.uniform(-1, 1) for _ in range(int(seconds * RATE))]
    value, out = 0.0, []
    for turn in range(2):  # la primera vuelta solo deja el filtro como estará al repetirse
        out = []
        for sample in raw:
            value += (sample - value) * smooth
            out.append(value)
    return out


def write_sound(name, samples, peak):
    folder = os.path.join(CONTENT, "Sonidos", "Origen")
    os.makedirs(folder, exist_ok=True)
    scale = peak * 32767 / max(abs(s) for s in samples)
    with wave.open(os.path.join(folder, name + ".wav"), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<h", int(s * scale)) for s in samples))


def waves():
    seconds = 8.0
    body = noise(seconds, 0.08, 1)
    foam = noise(seconds, 0.5, 2)
    out = []
    for i, (low, high) in enumerate(zip(body, foam)):
        swell = 0.5 - 0.5 * math.cos(2 * math.pi * 2 * i / len(body))  # dos olas, y en silencio al empezar y al acabar
        out.append(low * (0.25 + swell) + 0.12 * high * swell ** 3)
    return out


def fire():
    seconds = 4.0
    out = [0.3 * s for s in noise(seconds, 0.03, 3)]
    rng = random.Random(4)
    for _ in range(45):
        start, size, level = rng.randrange(len(out)), rng.randrange(80, 500), rng.uniform(0.1, 0.5)
        for i in range(size):
            out[(start + i) % len(out)] += level * rng.uniform(-1, 1) * (1 - i / size) ** 3
    return out


def bell():
    seconds = 7.0
    out = [0.0] * int(seconds * RATE)
    for start, level in ((0.0, 1.0), (1.3, 0.6)):
        for ratio, part, decay in ((1.0, 1.0, 1.1), (2.0, 0.6, 1.6), (2.76, 0.45, 2.4), (5.4, 0.2, 4.5)):
            for i in range(int(start * RATE), len(out)):
                t = i / RATE - start
                out[i] += level * part * math.exp(-decay * t) * min(1.0, t * 200) * math.sin(2 * math.pi * 330 * ratio * t)
    fade = int(0.5 * RATE)
    for i in range(fade):
        out[-1 - i] *= i / fade
    return out


write_sound("Olas", waves(), 0.7)
write_sound("Fuego", fire(), 0.7)
write_sound("Campana", bell(), 0.7)
