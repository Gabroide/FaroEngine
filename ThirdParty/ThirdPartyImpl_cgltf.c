/*
 * Unidad de traducción que genera la IMPLEMENTACIÓN de cgltf.
 *
 * Por qué un archivo aparte: las bibliotecas de un solo archivo solo emiten su código cuando se
 * define CGLTF_IMPLEMENTATION antes de incluirlas. Si lo hiciéramos dentro del Renderer, sus avisos
 * (código C99 ajeno) chocarían con /W4 /WX. Aquí se compilan con avisos desactivados, en su propio
 * proyecto, y el resto del motor solo ve la cabecera.
 */
#define _CRT_SECURE_NO_WARNINGS
#define CGLTF_IMPLEMENTATION
#include "cgltf/cgltf.h"
