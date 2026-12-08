# Etapa 05A — Framework I: UObject, World, Level y Actor

**Depende de:** 04C · **Modelo recomendado:** Opus

## Objetivo
Modelo de objetos de juego.

## Tareas
1. UObject reflejado con GC de marcado y barrido desde raíces (o referencias fuertes/débiles; justificar en ARQUITECTURA.md).
2. World, Level persistente y subniveles con carga y descarga.
3. AActor con ciclo de vida (BeginPlay, Tick, EndPlay, Destroy), spawn diferido y grupos de tick.
4. Guardar y cargar niveles en JSON.

## Criterios de aceptación
- Pruebas de GC sin fugas ni punteros colgantes.
- Nivel con actores guardado y recargado.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Componentes concretos.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
