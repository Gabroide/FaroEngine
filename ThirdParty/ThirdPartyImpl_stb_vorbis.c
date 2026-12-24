/*
 * Implementación de stb_vorbis, el decodificador de OGG Vorbis (ver ThirdPartyImpl_cgltf.c para el
 * porqué de este archivo). Solo se decodifican archivos completos en memoria: sin la interfaz de
 * E/S con FILE* ni la de datos por trozos, que no usamos.
 */
#define _CRT_SECURE_NO_WARNINGS
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb/stb_vorbis.c"
