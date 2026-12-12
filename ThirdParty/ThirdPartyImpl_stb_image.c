/*
 * Implementación de stb_image (ver ThirdPartyImpl_cgltf.c para el porqué de este archivo).
 * Solo los formatos que usamos: PNG, JPEG, TGA y BMP. Menos formatos = menos superficie de
 * ataque al abrir archivos de terceros y menos código en el binario.
 */
#define _CRT_SECURE_NO_WARNINGS
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_TGA
#define STBI_ONLY_BMP
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
