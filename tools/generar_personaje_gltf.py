"""Genera los personajes de la etapa 13A: mallas con esqueleto (y animaciones) hechas por código.

Escribe en Content/Meshes, cada uno con su .bin:
  - Personaje.gltf       1,8 m, con los clips Reposo, Andar y Correr. Es el del Runtime.
  - Personaje_Bajo.gltf  otras proporciones, otros nombres de hueso («mixamorig:muslo-izq») y otros ejes en
                         cada hueso, sin clips. Es el destino de las pruebas de retarget.

Por qué un script: igual que Muestra.gltf, contenido propio, reproducible y sin licencias de terceros.

Convención glTF: metros, +Y arriba, el personaje mira a +Z y su izquierda es +X. Un giro positivo alrededor
de X lleva hacia atrás lo que cuelga (piernas y brazos) y hacia delante lo que se alza (la espalda).
Uso:  python tools/generar_personaje_gltf.py
"""

import json
import math
import os
import struct

SEGMENTS = 12
KEYS = 16  # claves por ciclo, además de la última, que repite la primera
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Meshes")

# Nombre, padre y posición de la articulación en la pose de reposo.
BONES = [
    ("Raiz", None, (0.0, 0.0, 0.0)),
    ("Caderas", "Raiz", (0.0, 0.95, 0.0)),
    ("Columna", "Caderas", (0.0, 1.10, 0.0)),
    ("Pecho", "Columna", (0.0, 1.28, 0.0)),
    ("Cabeza", "Pecho", (0.0, 1.52, 0.0)),
]
for side, sign in (("Izq", 1.0), ("Der", -1.0)):
    BONES += [
        (f"Brazo_{side}", "Pecho", (0.21 * sign, 1.42, 0.0)),
        (f"Antebrazo_{side}", f"Brazo_{side}", (0.23 * sign, 1.15, 0.0)),
        (f"Mano_{side}", f"Antebrazo_{side}", (0.24 * sign, 0.90, 0.0)),
        (f"Muslo_{side}", "Caderas", (0.10 * sign, 0.92, 0.0)),
        (f"Pierna_{side}", f"Muslo_{side}", (0.10 * sign, 0.50, 0.0)),
        (f"Pie_{side}", f"Pierna_{side}", (0.10 * sign, 0.09, 0.0)),
    ]
INDEX = {name: i for i, (name, _, _) in enumerate(BONES)}

MATERIALS = [
    ("Piel", (0.80, 0.58, 0.44)),
    ("Camisa", (0.85, 0.36, 0.10)),
    ("Pantalon", (0.12, 0.18, 0.34)),
    ("Zapatos", (0.06, 0.06, 0.07)),
    ("Visor", (0.92, 0.92, 0.86)),  # marca la cara: se ve hacia dónde mira
]


# --- cuaterniones (x, y, z, w) ---------------------------------------------------------------------------
def quat(axis, degrees):
    half = math.radians(degrees) / 2
    return tuple(a * math.sin(half) for a in axis) + (math.cos(half),)


def mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def conj(q):
    return (-q[0], -q[1], -q[2], q[3])


def rotate(q, v):
    return mul(mul(q, (*v, 0.0)), conj(q))[:3]


X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)


class Mesh:
    """Vértices con sus huesos y triángulos repartidos por material."""

    def __init__(self):
        self.positions, self.normals, self.joints, self.weights = [], [], [], []
        self.indices = {i: [] for i in range(len(MATERIALS))}

    def vertex(self, p, n, weights):
        length = math.sqrt(sum(c * c for c in n)) or 1.0
        items = [(INDEX[name], w) for name, w in weights.items() if w > 1e-4]
        total = sum(w for _, w in items)
        items = (items + [(0, 0.0)] * 4)[:4]
        self.positions.append(p)
        self.normals.append(tuple(c / length for c in n))
        self.joints.append([j for j, _ in items])
        self.weights.append([w / total for _, w in items])
        return len(self.positions) - 1

    def triangle(self, material, a, b, c):
        """Orden antihorario visto desde fuera, según las normales de sus vértices."""
        pa, pb, pc = (self.positions[i] for i in (a, b, c))
        e1 = [pb[i] - pa[i] for i in range(3)]
        e2 = [pc[i] - pa[i] for i in range(3)]
        cross = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
        if max(abs(v) for v in cross) < 1e-10:
            return  # en los polos el anillo es un punto
        outward = [sum(self.normals[i][k] for i in (a, b, c)) for k in range(3)]
        if sum(cross[i] * outward[i] for i in range(3)) < 0:
            b, c = c, b
        self.indices[material] += [a, b, c]

    def rings(self, material, rings):
        """rings: (centro, radio x, radio z, inclinación vertical de la normal, pesos), de abajo arriba."""
        base = len(self.positions)
        for (cx, cy, cz), rx, rz, up, weights in rings:
            for i in range(SEGMENTS + 1):
                s, c = math.sin(2 * math.pi * i / SEGMENTS), math.cos(2 * math.pi * i / SEGMENTS)
                self.vertex((cx + rx * s, cy, cz + rz * c), (s, up, c), weights)
        row = SEGMENTS + 1
        for r in range(len(rings) - 1):
            for i in range(SEGMENTS):
                a, b = base + r * row + i, base + (r + 1) * row + i
                self.triangle(material, a, a + 1, b + 1)
                self.triangle(material, a, b + 1, b)

    def ellipsoid(self, material, center, radii, weights, steps=8):
        rings = []
        for k in range(steps + 1):
            angle = -math.pi / 2 + math.pi * k / steps
            c, s = math.cos(angle), math.sin(angle)
            up = s / max(c, 1e-3)
            rings.append(((center[0], center[1] + radii[1] * s, center[2]), radii[0] * c, radii[2] * c, up, weights(center[1] + radii[1] * s)))
        self.rings(material, rings)


def chain_weights(chain, blend):
    """chain: [(hueso, altura de su articulación)] de arriba abajo. Cerca de cada una se reparten el peso."""

    def weights(y):
        out = {chain[0][0]: 1.0}
        for (upper, _), (lower, joint) in zip(chain, chain[1:]):
            t = min(max((joint + blend - y) / (2 * blend), 0.0), 1.0)
            t = t * t * (3 - 2 * t)
            out[lower] = out[upper] * t
            out[upper] *= 1 - t
        return out

    return weights


def tube(mesh, material, profile, weights, steps):
    """profile: [(y, x, radio x, radio z)] de abajo arriba; se afina en anillos y se cierra por los extremos."""
    rings = []
    for (y0, x0, a0, b0), (y1, x1, a1, b1) in zip(profile, profile[1:]):
        for k in range(steps):
            t = k / steps
            y = y0 + (y1 - y0) * t
            rings.append(((x0 + (x1 - x0) * t, y, 0.0), a0 + (a1 - a0) * t, b0 + (b1 - b0) * t, 0.0, weights(y)))
    y, x, a, b = profile[-1]
    rings.append(((x, y, 0.0), a, b, 0.0, weights(y)))
    first, last = rings[0], rings[-1]
    mesh.rings(material, [(first[0], 1e-4, 1e-4, -50.0, first[4]), (first[0], first[1], first[2], -50.0, first[4])])
    mesh.rings(material, rings)
    mesh.rings(material, [(last[0], last[1], last[2], 50.0, last[4]), (last[0], 1e-4, 1e-4, 50.0, last[4])])


def build_mesh():
    mesh = Mesh()
    spine = chain_weights([("Pecho", 9.0), ("Columna", 1.28), ("Caderas", 1.10)], 0.07)
    tube(mesh, 2, [(0.84, 0, 0.14, 0.10), (0.92, 0, 0.165, 0.115), (1.00, 0, 0.155, 0.11)], spine, 2)
    tube(mesh, 1, [(1.00, 0, 0.150, 0.105), (1.12, 0, 0.145, 0.10), (1.32, 0, 0.19, 0.12), (1.44, 0, 0.18, 0.105), (1.49, 0, 0.08, 0.07)], spine, 4)
    neck = chain_weights([("Cabeza", 9.0), ("Pecho", 1.50)], 0.03)
    tube(mesh, 0, [(1.46, 0, 0.055, 0.055), (1.58, 0, 0.055, 0.055)], neck, 4)
    head = lambda y: {"Cabeza": 1.0}
    mesh.ellipsoid(0, (0, 1.67, 0), (0.095, 0.13, 0.115), head)
    mesh.ellipsoid(4, (0, 1.69, 0.085), (0.075, 0.03, 0.045), head)
    for side, sign in (("Izq", 1.0), ("Der", -1.0)):
        arm = chain_weights([(f"Brazo_{side}", 9.0), (f"Antebrazo_{side}", 1.15), (f"Mano_{side}", 0.90)], 0.05)
        tube(mesh, 1, [(1.10, 0.232 * sign, 0.045, 0.045), (1.40, 0.212 * sign, 0.058, 0.058), (1.46, 0.195 * sign, 0.035, 0.035)], arm, 5)
        tube(mesh, 0, [(0.88, 0.24 * sign, 0.030, 0.032), (1.12, 0.231 * sign, 0.040, 0.040)], arm, 5)
        mesh.ellipsoid(0, (0.242 * sign, 0.83, 0.0), (0.030, 0.075, 0.045), arm)
        leg = chain_weights([(f"Muslo_{side}", 9.0), (f"Pierna_{side}", 0.50), (f"Pie_{side}", 0.09)], 0.06)
        tube(mesh, 2, [(0.08, 0.10 * sign, 0.045, 0.05), (0.48, 0.10 * sign, 0.058, 0.062), (0.92, 0.095 * sign, 0.082, 0.09)], leg, 7)
        mesh.ellipsoid(3, (0.10 * sign, 0.05, 0.05), (0.052, 0.05, 0.13), lambda y, s=side: {f"Pie_{s}": 1.0})
    return mesh


# --- animaciones -------------------------------------------------------------------------------------------
def gait(swing, knee_base, knee, arm, elbow, lean, twist, sink, bob):
    """Un ciclo de dos pasos. Devuelve una función: fase (0..1) → giros por hueso y altura de la cadera."""

    def pose(phase):
        out = {}
        for side, offset in (("Izq", 0.0), ("Der", 0.5)):
            wave = 2 * math.pi * (phase + offset)
            out[f"Muslo_{side}"] = quat(X, -swing * math.sin(wave) - knee_base * 0.5)
            # La rodilla se dobla mientras la pierna va hacia delante: así el pie no roza el suelo.
            out[f"Pierna_{side}"] = quat(X, knee_base + knee * max(0.0, math.cos(wave)) ** 1.5)
            out[f"Pie_{side}"] = quat(X, -knee_base * 0.5 + swing * 0.3 * math.sin(wave))
            # El brazo va al revés que la pierna de su lado.
            out[f"Brazo_{side}"] = quat(X, arm * math.sin(wave))
            out[f"Antebrazo_{side}"] = quat(X, -elbow - arm * 0.3 * max(0.0, -math.sin(wave)))
        turn = twist * math.sin(2 * math.pi * phase)
        out["Caderas"] = quat(Y, -turn)
        out["Columna"] = mul(quat(Y, turn), quat(X, lean))
        out["Pecho"] = quat(Y, turn)
        out["Cabeza"] = mul(quat(Y, -turn), quat(X, -lean))
        return out, -sink + bob * math.cos(4 * math.pi * phase)

    return pose


def idle(phase):
    breath = math.sin(2 * math.pi * phase)
    out = {"Columna": quat(X, 0.8 * breath), "Pecho": quat(X, -1.6 * breath), "Cabeza": quat(X, 0.8 * breath)}
    for side, sign in (("Izq", 1.0), ("Der", -1.0)):
        out[f"Brazo_{side}"] = quat(Z, sign * (3.0 + 1.0 * breath))
        out[f"Antebrazo_{side}"] = quat(X, -10.0)
    return out, 0.004 * breath


def jump(phase):
    """No es un ciclo: se encoge, se estira al subir y recoge las piernas. Se queda así hasta tocar el suelo."""
    crouch = max(0.0, 1.0 - phase / 0.25)
    tuck = min(max((phase - 0.35) / 0.65, 0.0), 1.0)
    tuck = tuck * tuck * (3 - 2 * tuck)
    out = {"Columna": quat(X, 14 * crouch + 5 * tuck), "Pecho": quat(X, 4 * tuck), "Cabeza": quat(X, -10 * crouch - 6 * tuck)}
    for side, sign, bend in (("Izq", 1.0, 1.0), ("Der", -1.0, 0.55)):
        out[f"Muslo_{side}"] = quat(X, -35 * crouch - 48 * bend * tuck)
        out[f"Pierna_{side}"] = quat(X, 65 * crouch + 70 * bend * tuck)
        out[f"Pie_{side}"] = quat(X, -28 * crouch + 22 * tuck)
        out[f"Brazo_{side}"] = mul(quat(Z, sign * (6 + 26 * tuck)), quat(X, 35 * crouch - 45 * tuck))
        out[f"Antebrazo_{side}"] = quat(X, -20 - 30 * tuck)
    return out, -0.10 * crouch


CLIPS = [
    ("Reposo", 3.0, idle),
    ("Andar", 1.0, gait(swing=24, knee_base=4, knee=48, arm=20, elbow=14, lean=2, twist=4, sink=0.035, bob=0.022)),
    ("Correr", 0.64, gait(swing=40, knee_base=16, knee=80, arm=38, elbow=80, lean=9, twist=7, sink=0.06, bob=0.035)),
    ("Saltar", 0.45, jump),
]


class Blob:
    def __init__(self):
        self.data, self.views, self.accessors = bytearray(), [], []

    def add(self, fmt, component, kind, rows, target=None, bounds=False):
        while len(self.data) % 4:
            self.data.append(0)
        view = {"buffer": 0, "byteOffset": len(self.data)}
        for row in rows:
            self.data += struct.pack("<" + fmt, *row)
        view["byteLength"] = len(self.data) - view["byteOffset"]
        if target:
            view["target"] = target
        self.views.append(view)
        accessor = {"bufferView": len(self.views) - 1, "componentType": component, "count": len(rows), "type": kind}
        if bounds:
            # Los límites, tal como quedan en 32 bits: es lo que comprueban los validadores.
            columns = list(zip(*[struct.unpack("<" + fmt, struct.pack("<" + fmt, *row)) for row in rows]))
            accessor["min"], accessor["max"] = [min(c) for c in columns], [max(c) for c in columns]
        self.accessors.append(accessor)
        return len(self.accessors) - 1


def write(name, rename, reshape, axes, clips):
    """reshape: punto → punto con otras proporciones. axes: hueso → giro de sus ejes en reposo."""
    mesh = build_mesh()
    heads = [reshape(p) for _, _, p in BONES]
    world = [axes(bone) for bone, _, _ in BONES]
    parents = [INDEX[p] if p else None for _, p, _ in BONES]
    nodes = []
    for i, (bone, _, _) in enumerate(BONES):
        parent = parents[i]
        back = conj(world[parent]) if parent is not None else (0, 0, 0, 1)
        origin = heads[parent] if parent is not None else (0, 0, 0)
        node = {"name": rename(bone), "translation": list(rotate(back, [heads[i][k] - origin[k] for k in range(3)])), "rotation": list(mul(back, world[i]))}
        children = [c for c, p in enumerate(parents) if p == i]
        if children:
            node["children"] = children
        nodes.append(node)
    nodes.append({"name": name, "mesh": 0, "skin": 0})

    blob = Blob()
    primitives = []
    for material, indices in mesh.indices.items():
        # Cada material, con sus propios vértices: el importador lee entera la lista de cada primitiva.
        used = sorted(set(indices))
        local = {old: new for new, old in enumerate(used)}
        attributes = {
            "POSITION": blob.add("3f", 5126, "VEC3", [reshape(mesh.positions[i]) for i in used], 34962, True),
            "NORMAL": blob.add("3f", 5126, "VEC3", [mesh.normals[i] for i in used], 34962),
            "JOINTS_0": blob.add("4B", 5121, "VEC4", [mesh.joints[i] for i in used], 34962),
            "WEIGHTS_0": blob.add("4f", 5126, "VEC4", [mesh.weights[i] for i in used], 34962),
        }
        primitives.append({"attributes": attributes, "material": material,
                           "indices": blob.add("H", 5123, "SCALAR", [(local[i],) for i in indices], 34963)})
    binds = []
    for head, q in zip(heads, world):
        inverse = conj(q)
        columns = [rotate(inverse, axis) for axis in (X, Y, Z)]
        offset = rotate(inverse, [-c for c in head])
        binds.append([*columns[0], 0, *columns[1], 0, *columns[2], 0, *offset, 1])
    skin = {"joints": list(range(len(BONES))), "skeleton": 0, "inverseBindMatrices": blob.add("16f", 5126, "MAT4", binds)}

    animations = []
    for clip, duration, pose in clips:
        poses = [pose(k / KEYS) for k in range(KEYS + 1)]
        times = blob.add("f", 5126, "SCALAR", [(duration * k / KEYS,) for k in range(KEYS + 1)], None, True)
        samplers, channels = [], []

        def channel(bone, path, accessor):
            samplers.append({"input": times, "output": accessor, "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": INDEX[bone], "path": path}})

        for bone in poses[0][0]:
            channel(bone, "rotation", blob.add("4f", 5126, "VEC4", [p[bone] for p, _ in poses]))
        hips = nodes[INDEX["Caderas"]]["translation"]
        channel("Caderas", "translation", blob.add("3f", 5126, "VEC3", [(hips[0], hips[1] + dy, hips[2]) for _, dy in poses]))
        animations.append({"name": clip, "samplers": samplers, "channels": channels})

    gltf = {
        "asset": {"version": "2.0", "generator": "FaroEngine tools/generar_personaje_gltf.py"},
        "scene": 0,
        "scenes": [{"name": name, "nodes": [0, len(nodes) - 1]}],
        "nodes": nodes,
        "skins": [skin],
        "meshes": [{"name": name, "primitives": primitives}],
        "materials": [{"name": m, "pbrMetallicRoughness": {"baseColorFactor": [*color, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.8}}
                      for m, color in MATERIALS],
        "buffers": [{"uri": f"{name}.bin", "byteLength": len(blob.data)}],
        "bufferViews": blob.views,
        "accessors": blob.accessors,
    }
    if animations:
        gltf["animations"] = animations
    with open(os.path.join(OUT_DIR, f"{name}.bin"), "wb") as f:
        f.write(blob.data)
    with open(os.path.join(OUT_DIR, f"{name}.gltf"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(gltf, f, indent=1)
    triangles = sum(len(i) for i in mesh.indices.values()) // 3
    print(f"{name}.gltf: {len(mesh.positions)} vértices, {triangles} triángulos, {len(BONES)} huesos, {len(animations)} clips.")


def short(p):
    """Piernas cortas (60 %), tronco algo menor (85 %) y cuerpo un poco más ancho."""
    y = p[1] * 0.6 if p[1] <= 0.95 else 0.95 * 0.6 + (p[1] - 0.95) * 0.85
    return (p[0] * 1.1, y, p[2])


def twisted(bone):
    """Ejes de hueso distintos, como los que deja cada programa de modelado."""
    if "Brazo" in bone or "Antebrazo" in bone or "Mano" in bone:
        return quat(Z, 90 if "Izq" in bone else -90)
    if "Muslo" in bone or "Pierna" in bone:
        return quat(X, 180)
    return quat(Y, 90) if bone == "Pecho" else (0, 0, 0, 1)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    write("Personaje", lambda bone: bone, lambda p: p, lambda bone: (0, 0, 0, 1), CLIPS)
    write("Personaje_Bajo", lambda bone: "mixamorig:" + bone.lower().replace("_", "-"), short, twisted, [])


if __name__ == "__main__":
    main()
