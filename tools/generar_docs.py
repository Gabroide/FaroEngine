"""Pone al día lo que la documentación copia del código (etapa 15C):

  docs/ATAJOS.md   entero: la tabla de órdenes que exporta el editor
  docs/API.md      solo el índice de cabeceras, entre las dos marcas

Lo demás se escribe a mano. Las pruebas Docs.* fallan si se queda atrás.
Uso, con el editor ya compilado:  python tools/generar_docs.py [Development]
"""

import glob
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
CONFIG = sys.argv[1] if len(sys.argv) > 1 else "Development"
MODULES = (
    ("Core", "tipos, matemáticas, textos, reflexión, archivos y tareas"),
    ("Platform", "ventanas, tiempo y dispositivos de entrada"),
    ("Renderer", "dibujo con Direct3D 11"),
    ("Audio", "reproducción, mezcla y sonido 3D"),
    ("Physics", "formas, consultas y simulación"),
    ("Engine", "objetos, mundo, actores, componentes, interfaz y proyectos"),
    ("Scripting", "código del juego en C++ y grafos"),
    ("AccessibilityKit", "lectores de pantalla, narrador y anuncios"),
)
BEGIN, END = "<!-- indice: inicio -->", "<!-- indice: fin -->"


def read(path):
    with open(path, encoding="utf-8-sig") as file:
        return file.read().replace("\r\n", "\n")


def write(path, text):
    with open(path, "w", encoding="utf-8", newline="\n") as file:
        file.write(text)


def purpose(path):
    """La primera frase del comentario que abre la cabecera."""
    words = []
    for line in read(path).split("\n"):
        text = line[2:].strip() if line.startswith("//") else ""
        if not text:
            break
        words.append(text)
    text = " ".join(words).split(" — ", 1)[1]
    # Un punto cierra la frase si detrás empieza otra: así «3.5» o «Nivel.json» no la cortan.
    text = re.split(r"(?<=[.:])\s+(?=[A-ZÁÉÍÓÚÑ¿¡«])", text)[0].rstrip(".:")
    return text[0].upper() + text[1:].replace("|", "\\|") + "."


def shortcuts():
    with tempfile.TemporaryDirectory() as folder:
        table = os.path.join(folder, "atajos.md")
        subprocess.run([os.path.join(ROOT, "Binaries", "x64", CONFIG, "Editor.exe"), "--exportar-atajos", table], check=True, timeout=30)
        return read(table).strip()


def headers():
    lines = []
    for module, about in MODULES:
        public = os.path.join(ROOT, module, "Public")
        lines += ["### %s: %s" % (module, about), "", "| Cabecera | Para qué sirve |", "|---|---|"]
        for path in sorted(glob.glob(os.path.join(public, "**", "*.h"), recursive=True), key=str.lower):
            lines.append("| `%s` | %s |" % (os.path.relpath(path, public).replace(os.sep, "/"), purpose(path)))
        lines.append("")
    return "\n".join(lines)


write(os.path.join(ROOT, "docs", "ATAJOS.md"), """# Órdenes y atajos del editor

Todas las órdenes del editor, por menús, con el atajo de serie. Esta página la genera el propio editor con
`python tools/generar_docs.py`: no la cambies a mano. Cómo se usan está en el [manual](MANUAL.md).

- Un atajo puede repetirse en paneles distintos: vale el del panel que tiene el foco.
- «Sin atajo» no quiere decir que haga falta el ratón: la orden está en su menú y en la paleta, **Ctrl+Mayús+P**.
- Los atajos vigentes en tu equipo, con tus cambios, se leen en el editor con **Ctrl+F1**.

%s
""" % shortcuts())

API = os.path.join(ROOT, "docs", "API.md")
text = read(API)
write(API, text[:text.index(BEGIN) + len(BEGIN)] + "\n\n" + headers() + "\n" + text[text.index(END):])
