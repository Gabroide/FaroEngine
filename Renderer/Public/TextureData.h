// TextureData.h — texturas en la CPU: carga desde disco o memoria y generación de mipmaps.
//
// Formato intermedio entre el archivo (PNG, JPEG, TGA, BMP o DDS) y la GPU (FTexture2D):
//   - PNG/JPEG/TGA/BMP se decodifican con stb_image siempre a RGBA de 8 bits por canal.
//   - DDS se lee con un analizador propio (es un formato sencillo: cabecera + datos tal cual
//     los espera la GPU). Admite RGBA/BGRA de 8 bits y los comprimidos BC1–BC5 y BC7. Si trae
//     mipmaps, se usan; los comprimidos no se pueden promediar en la CPU sin descomprimirlos.
//   - GenerateMipmaps crea la cadena completa (hasta 1×1) promediando bloques de 2×2 píxeles.
//
// Por qué mipmaps: al alejarse la cámara, muchos texels caen en un mismo píxel. Sin versiones
// reducidas, el muestreo "salta" entre texels y la textura parpadea (aliasing), algo molesto
// para cualquiera y especialmente para personas con fotosensibilidad o migraña.
//
// Espacio de color: los datos se guardan tal cual vienen (sin convertir de sRGB a lineal), igual
// que la swap chain BGRA UNORM de la etapa 04A. Ver docs/ESTADO.md (decisiones de diseño).
#pragma once

#include <filesystem>
#include <vector>

#include "Containers/Array.h"
#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::Renderer
{
    enum class ETextureFormat : uint8
    {
        RGBA8, // 4 bytes por píxel, orden R, G, B, A en memoria
        BC1,   // bloques de 4×4 en 8 bytes (color, alfa de 1 bit)
        BC2,   // 16 bytes por bloque (alfa explícito de 4 bits)
        BC3,   // 16 bytes por bloque (alfa interpolado)
        BC4,   // 8 bytes por bloque, un canal
        BC5,   // 16 bytes por bloque, dos canales (mapas de normales)
        BC7,   // 16 bytes por bloque, alta calidad
    };

    [[nodiscard]] bool IsCompressed(ETextureFormat Format) noexcept;
    // Bytes por bloque de 4×4 (comprimidos) o por píxel (RGBA8).
    [[nodiscard]] uint32 GetBytesPerBlockOrPixel(ETextureFormat Format) noexcept;
    // Bytes por fila de bloques (comprimidos) o de píxeles (RGBA8) para un nivel de ese ancho.
    [[nodiscard]] uint32 ComputeRowPitch(ETextureFormat Format, uint32 Width) noexcept;
    // Filas de bloques (comprimidos) o de píxeles (RGBA8) para un nivel de ese alto.
    [[nodiscard]] uint32 ComputeRowCount(ETextureFormat Format, uint32 Height) noexcept;
    // Niveles de una cadena completa: 1 + floor(log2(max(Ancho, Alto))).
    [[nodiscard]] uint32 ComputeFullMipCount(uint32 Width, uint32 Height) noexcept;
    // Nombre legible del formato ("RGBA8", "BC7"…), para el registro y los anuncios.
    [[nodiscard]] const char* GetFormatName(ETextureFormat Format) noexcept;

    struct FTextureMip
    {
        uint32 Width = 0;
        uint32 Height = 0;
        uint32 RowPitch = 0; // bytes por fila (de píxeles o de bloques)
        std::vector<uint8> Bytes;
    };

    struct FTextureData
    {
        ETextureFormat Format = ETextureFormat::RGBA8;
        TArray<FTextureMip> Mips; // Mips[0] es la imagen a tamaño completo

        [[nodiscard]] bool IsValid() const noexcept { return !Mips.empty() && Mips[0].Width > 0 && Mips[0].Height > 0; }
        [[nodiscard]] uint32 GetWidth() const noexcept { return Mips.empty() ? 0 : Mips[0].Width; }
        [[nodiscard]] uint32 GetHeight() const noexcept { return Mips.empty() ? 0 : Mips[0].Height; }

        // Textura RGBA8 de un nivel a partir de píxeles 0xAABBGGRR (como FTexture2D::Create).
        static FTextureData MakeRGBA8(uint32 Width, uint32 Height, const uint32* Pixels);
    };

    // Decodifica una imagen ya leída en memoria. Detecta DDS por su firma; el resto lo intenta
    // stb_image. OutError recibe un mensaje legible si falla.
    bool LoadTextureFromMemory(const uint8* Data, size_t Size, FTextureData& Out, FString& OutError);
    bool LoadTextureFromFile(const std::filesystem::path& Path, FTextureData& Out, FString& OutError);

    // Rellena la cadena completa de mipmaps de una textura RGBA8 de un solo nivel. No hace nada
    // (y devuelve false) si ya tiene varios niveles o está comprimida.
    bool GenerateMipmaps(FTextureData& Texture);
}
