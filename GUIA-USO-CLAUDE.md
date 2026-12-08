# Guía de uso con Claude (para quien dirige el proyecto)

## Qué hace cada archivo
| Archivo | Para qué sirve | Por qué ahorra tokens |
|---|---|---|
| `CLAUDE.md` | Contexto maestro que Claude Code carga solo en cada sesión | Ya no hay que pegar el prompt maestro |
| `docs/ESTADO.md` | Memoria entre sesiones (≤150 líneas) | Claude no necesita releer el código para saber dónde está |
| `docs/etapas/ETAPA-XX.md` | Una etapa por archivo | Claude lee solo la etapa activa |
| `docs/etapas/INDICE.md` | Mapa de las 46 etapas, dependencias y modelo | Solo para ti |
| `.claude/commands/*.md` | Comandos `/etapa`, `/cerrar-etapa`, `/compilar`, `/revisar-a11y`, `/estado` | Instrucciones repetidas en una palabra |
| `.claude/agents/revisor-accesibilidad.md` | Subagente auditor (solo lectura, Sonnet) | La auditoría no llena el contexto principal |
| `.claude/settings.json` | Prohíbe leer Binaries, Intermediate, .vs, .pdb, .obj; permite los scripts | Evita lecturas inútiles y confirmaciones |
| `tools/build.cmd`, `tools/test.cmd` | Compilación y pruebas con salida filtrada a errores | Un log de MSBuild completo puede gastar miles de tokens |

## Ciclo de trabajo por etapa
1. `/clear` (contexto limpio en cada etapa: es el mayor ahorro).
2. `/etapa 06B` → Claude propone un plan corto → respondes "ok".
3. Claude implementa y compila. Si se atasca: `/compilar`.
4. Haces las pruebas manuales que te indique (NVDA, Narrador, solo ratón...).
5. `/revisar-a11y` (etapas con interfaz) y `/cerrar-etapa`.
6. Commit. Vuelta al paso 1.

Si una sesión se alarga dentro de la misma etapa, usa `/compact` en lugar de empezar de cero.

## Elección de modelo
El índice marca **Opus** en las etapas de diseño delicado (reflexión, GC, transacciones, física,
scripting, UIA de la escena y del runtime, auditoría final) y **Sonnet** en el resto. Cambia con `/model`.
Usar Sonnet donde basta es el segundo mayor ahorro.

## Etapas subdivididas
Las 16 etapas originales son ahora 46 (00 a 15C). Las más largas se partieron:
Core (3), Plataforma (2), Editor (3), Renderer (3), Framework (3), Viewport (3), Details (3),
Assets (2), Física (3), Scripting (5), UI de juego (4), Animación y efectos (4), Proyectos y
empaquetado (3), Final (3). Audio se mantiene como una sola etapa.

## Si usas Claude en la web en vez de Claude Code
Crea un Proyecto, pega el contenido de `CLAUDE.md` en sus instrucciones y sube `ESTADO.md`.
En cada chat nuevo adjunta solo el archivo de la etapa activa. Los comandos de `.claude/` y los scripts
no funcionan allí; copia a mano el texto del comando que necesites.

## Instalación
Copia todo el contenido de esta carpeta en la raíz del repositorio (donde estará `FaroEngine.sln`)
y abre Claude Code en esa carpeta. Empieza con `/etapa 00`.
