// TextureData.cpp — decodificación de imágenes (stb_image y DDS) y mipmaps (ver TextureData.h).
#include "TextureData.h"

#include <climits>
#include <cstring>
#include <fstream>

#include <stb/stb_image.h>

#include "RendererModule.h"
#include "String/Text.h"

namespace Faro::Renderer
{
    bool IsCompressed(ETextureFormat Format) noexcept { return Format != ETextureFormat::RGBA8; }

    uint32 GetBytesPerBlockOrPixel(ETextureFormat Format) noexcept
    {
        switch (Format)
        {
        case ETextureFormat::BC1:
        case ETextureFormat::BC4:
            return 8;
        case ETextureFormat::BC2:
        case ETextureFormat::BC3:
        case ETextureFormat::BC5:
        case ETextureFormat::BC7:
            return 16;
        case ETextureFormat::RGBA8:
        default:
            return 4;
        }
    }

    uint32 ComputeRowPitch(ETextureFormat Format, uint32 Width) noexcept
    {
        // Un bloque comprimido cubre 4×4 píxeles: un nivel de 1 o 2 píxeles ocupa un bloque entero.
        const uint32 Units = IsCompressed(Format) ? (Width + 3) / 4 : Width;
        return (Units > 0 ? Units : 1) * GetBytesPerBlockOrPixel(Format);
    }

    uint32 ComputeRowCount(ETextureFormat Format, uint32 Height) noexcept
    {
        const uint32 Rows = IsCompressed(Format) ? (Height + 3) / 4 : Height;
        return Rows > 0 ? Rows : 1;
    }

    uint32 ComputeFullMipCount(uint32 Width, uint32 Height) noexcept
    {
        uint32 Largest = Width > Height ? Width : Height;
        uint32 Count = 1;
        while (Largest > 1)
        {
            Largest /= 2;
            ++Count;
        }
        return Count;
    }

    const char* GetFormatName(ETextureFormat Format) noexcept
    {
        switch (Format)
        {
        case ETextureFormat::RGBA8:
            return "RGBA8";
        case ETextureFormat::BC1:
            return "BC1";
        case ETextureFormat::BC2:
            return "BC2";
        case ETextureFormat::BC3:
            return "BC3";
        case ETextureFormat::BC4:
            return "BC4";
        case ETextureFormat::BC5:
            return "BC5";
        case ETextureFormat::BC7:
            return "BC7";
        }
        return "?";
    }

    FTextureData FTextureData::MakeRGBA8(uint32 Width, uint32 Height, const uint32* Pixels)
    {
        FTextureData Result;
        FTextureMip Mip;
        Mip.Width = Width;
        Mip.Height = Height;
        Mip.RowPitch = Width * 4;
        Mip.Bytes.resize(static_cast<size_t>(Mip.RowPitch) * Height);
        if (Pixels != nullptr && !Mip.Bytes.empty())
        {
            std::memcpy(Mip.Bytes.data(), Pixels, Mip.Bytes.size());
        }
        Result.Mips.push_back(std::move(Mip));
        return Result;
    }

    namespace
    {
        // ------------------------------------------------------------------ DDS
        // Estructuras del formato tal como están en el archivo (documentación de DirectX:
        // "DDS_HEADER" y "DDS_HEADER_DXT10"). Se leen con memcpy, sin depender de alineaciones.
        constexpr uint32 DdsMagic = 0x20534444; // "DDS "
        constexpr uint32 DdpfFourCC = 0x4;
        constexpr uint32 DdpfRgb = 0x40;
        constexpr uint32 DdscCaps2Cubemap = 0x200;
        constexpr uint32 DdscCaps2Volume = 0x200000;

        struct FDdsPixelFormat
        {
            uint32 Size;
            uint32 Flags;
            uint32 FourCC;
            uint32 RgbBitCount;
            uint32 RMask;
            uint32 GMask;
            uint32 BMask;
            uint32 AMask;
        };
        struct FDdsHeader
        {
            uint32 Size;
            uint32 Flags;
            uint32 Height;
            uint32 Width;
            uint32 PitchOrLinearSize;
            uint32 Depth;
            uint32 MipMapCount;
            uint32 Reserved1[11];
            FDdsPixelFormat PixelFormat;
            uint32 Caps;
            uint32 Caps2;
            uint32 Caps3;
            uint32 Caps4;
            uint32 Reserved2;
        };
        struct FDdsHeaderDx10
        {
            uint32 DxgiFormat;
            uint32 ResourceDimension;
            uint32 MiscFlag;
            uint32 ArraySize;
            uint32 MiscFlags2;
        };
        static_assert(sizeof(FDdsHeader) == 124, "La cabecera DDS mide 124 bytes.");
        static_assert(sizeof(FDdsHeaderDx10) == 20, "La cabecera DX10 mide 20 bytes.");

        [[nodiscard]] constexpr uint32 MakeFourCC(char A, char B, char C, char D) noexcept
        {
            return static_cast<uint32>(static_cast<uint8>(A)) | (static_cast<uint32>(static_cast<uint8>(B)) << 8) |
                   (static_cast<uint32>(static_cast<uint8>(C)) << 16) | (static_cast<uint32>(static_cast<uint8>(D)) << 24);
        }

        // Valores de DXGI_FORMAT (no incluimos dxgi aquí: así este archivo no depende de Direct3D).
        bool FormatFromDxgi(uint32 Dxgi, ETextureFormat& Out, bool& bSwapRB)
        {
            bSwapRB = false;
            switch (Dxgi)
            {
            case 28: // R8G8B8A8_UNORM
            case 29: // R8G8B8A8_UNORM_SRGB
                Out = ETextureFormat::RGBA8;
                return true;
            case 87: // B8G8R8A8_UNORM
            case 91: // B8G8R8A8_UNORM_SRGB
                Out = ETextureFormat::RGBA8;
                bSwapRB = true;
                return true;
            case 71: // BC1_UNORM
            case 72:
                Out = ETextureFormat::BC1;
                return true;
            case 74: // BC2_UNORM
            case 75:
                Out = ETextureFormat::BC2;
                return true;
            case 77: // BC3_UNORM
            case 78:
                Out = ETextureFormat::BC3;
                return true;
            case 80: // BC4_UNORM
                Out = ETextureFormat::BC4;
                return true;
            case 83: // BC5_UNORM
                Out = ETextureFormat::BC5;
                return true;
            case 98: // BC7_UNORM
            case 99:
                Out = ETextureFormat::BC7;
                return true;
            default:
                return false;
            }
        }

        bool LoadDds(const uint8* Data, size_t Size, FTextureData& Out, FString& OutError)
        {
            if (Size < 4 + sizeof(FDdsHeader))
            {
                OutError = FARO_TEXT("Assets", "DdsCabecera", "El archivo DDS está truncado (no cabe la cabecera).").ToString();
                return false;
            }
            FDdsHeader Header;
            std::memcpy(&Header, Data + 4, sizeof(Header));
            size_t Offset = 4 + sizeof(Header);
            if (Header.Size != 124 || Header.PixelFormat.Size != 32 || Header.Width == 0 || Header.Height == 0 ||
                Header.Width > 16384 || Header.Height > 16384)
            {
                OutError = FARO_TEXT("Assets", "DdsCabeceraMal", "La cabecera DDS no es válida.").ToString();
                return false;
            }
            if ((Header.Caps2 & (DdscCaps2Cubemap | DdscCaps2Volume)) != 0)
            {
                OutError = FARO_TEXT("Assets", "DdsCubo", "Los DDS de cubo o de volumen aún no se admiten (solo texturas 2D).").ToString();
                return false;
            }

            ETextureFormat Format = ETextureFormat::RGBA8;
            bool bSwapRB = false;
            const FDdsPixelFormat& Pf = Header.PixelFormat;
            if ((Pf.Flags & DdpfFourCC) != 0)
            {
                if (Pf.FourCC == MakeFourCC('D', 'X', '1', '0'))
                {
                    if (Size < Offset + sizeof(FDdsHeaderDx10))
                    {
                        OutError = FARO_TEXT("Assets", "DdsDx10", "El archivo DDS está truncado (falta la cabecera DX10).").ToString();
                        return false;
                    }
                    FDdsHeaderDx10 Dx10;
                    std::memcpy(&Dx10, Data + Offset, sizeof(Dx10));
                    Offset += sizeof(Dx10);
                    if (Dx10.ResourceDimension != 3 /* TEXTURE2D */ || Dx10.ArraySize > 1)
                    {
                        OutError = FARO_TEXT("Assets", "DdsMatriz", "El DDS no es una textura 2D simple (matriz o dimensión no admitida).").ToString();
                        return false;
                    }
                    if (!FormatFromDxgi(Dx10.DxgiFormat, Format, bSwapRB))
                    {
                        OutError = FormatText(FARO_TEXT("Assets", "DdsDxgi", "Formato DXGI {} de DDS no admitido."), Dx10.DxgiFormat);
                        return false;
                    }
                }
                else if (Pf.FourCC == MakeFourCC('D', 'X', 'T', '1'))
                {
                    Format = ETextureFormat::BC1;
                }
                else if (Pf.FourCC == MakeFourCC('D', 'X', 'T', '2') || Pf.FourCC == MakeFourCC('D', 'X', 'T', '3'))
                {
                    Format = ETextureFormat::BC2;
                }
                else if (Pf.FourCC == MakeFourCC('D', 'X', 'T', '4') || Pf.FourCC == MakeFourCC('D', 'X', 'T', '5'))
                {
                    Format = ETextureFormat::BC3;
                }
                else if (Pf.FourCC == MakeFourCC('A', 'T', 'I', '1') || Pf.FourCC == MakeFourCC('B', 'C', '4', 'U'))
                {
                    Format = ETextureFormat::BC4;
                }
                else if (Pf.FourCC == MakeFourCC('A', 'T', 'I', '2') || Pf.FourCC == MakeFourCC('B', 'C', '5', 'U'))
                {
                    Format = ETextureFormat::BC5;
                }
                else
                {
                    OutError = FARO_TEXT("Assets", "DdsFourCC", "Código FourCC de DDS no admitido.").ToString();
                    return false;
                }
            }
            else if ((Pf.Flags & DdpfRgb) != 0 && Pf.RgbBitCount == 32)
            {
                // Sin comprimir: las máscaras dicen en qué byte está cada canal.
                if (Pf.RMask == 0x000000FF && Pf.GMask == 0x0000FF00 && Pf.BMask == 0x00FF0000)
                {
                    Format = ETextureFormat::RGBA8;
                }
                else if (Pf.RMask == 0x00FF0000 && Pf.GMask == 0x0000FF00 && Pf.BMask == 0x000000FF)
                {
                    Format = ETextureFormat::RGBA8;
                    bSwapRB = true;
                }
                else
                {
                    OutError = FARO_TEXT("Assets", "DdsMascaras", "Máscaras de color de DDS no admitidas (solo RGBA o BGRA de 8 bits).").ToString();
                    return false;
                }
            }
            else
            {
                OutError = FARO_TEXT("Assets", "DdsPixel", "Formato de píxel de DDS no admitido.").ToString();
                return false;
            }

            // Sin canal alfa en las máscaras (X8R8G8B8): el alfa se fija a opaco al copiar.
            const bool bForceOpaque = Format == ETextureFormat::RGBA8 && (Pf.Flags & DdpfRgb) != 0 && Pf.AMask == 0 &&
                                      (Pf.Flags & DdpfFourCC) == 0;
            uint32 MipCount = Header.MipMapCount > 0 ? Header.MipMapCount : 1;
            const uint32 FullCount = ComputeFullMipCount(Header.Width, Header.Height);
            if (MipCount > FullCount)
            {
                MipCount = FullCount;
            }

            Out = {};
            Out.Format = Format;
            uint32 Width = Header.Width;
            uint32 Height = Header.Height;
            for (uint32 Level = 0; Level < MipCount; ++Level)
            {
                FTextureMip Mip;
                Mip.Width = Width;
                Mip.Height = Height;
                Mip.RowPitch = ComputeRowPitch(Format, Width);
                const size_t Bytes = static_cast<size_t>(Mip.RowPitch) * ComputeRowCount(Format, Height);
                if (Size - Offset < Bytes)
                {
                    OutError = FormatText(FARO_TEXT("Assets", "DdsMipmap", "El archivo DDS está truncado en el nivel de mipmap {}."), Level);
                    Out = {};
                    return false;
                }
                Mip.Bytes.assign(Data + Offset, Data + Offset + Bytes);
                Offset += Bytes;
                if (bSwapRB || bForceOpaque)
                {
                    for (size_t Pixel = 0; Pixel + 3 < Mip.Bytes.size(); Pixel += 4)
                    {
                        if (bSwapRB)
                        {
                            std::swap(Mip.Bytes[Pixel], Mip.Bytes[Pixel + 2]);
                        }
                        if (bForceOpaque)
                        {
                            Mip.Bytes[Pixel + 3] = 255;
                        }
                    }
                }
                Out.Mips.push_back(std::move(Mip));
                Width = Width > 1 ? Width / 2 : 1;
                Height = Height > 1 ? Height / 2 : 1;
            }
            return true;
        }
    }

    bool LoadTextureFromMemory(const uint8* Data, size_t Size, FTextureData& Out, FString& OutError)
    {
        Out = {};
        if (Data == nullptr || Size < 4)
        {
            OutError = FARO_TEXT("Assets", "ImagenVacia", "La imagen está vacía.").ToString();
            return false;
        }
        uint32 Magic = 0;
        std::memcpy(&Magic, Data, sizeof(Magic));
        if (Magic == DdsMagic)
        {
            return LoadDds(Data, Size, Out, OutError);
        }
        if (Size > static_cast<size_t>(INT_MAX))
        {
            OutError = FARO_TEXT("Assets", "ImagenGrande", "La imagen es demasiado grande.").ToString();
            return false;
        }
        int Width = 0;
        int Height = 0;
        int Channels = 0;
        // Siempre 4 canales: la GPU no tiene un formato RGB de 8 bits (24 bits por píxel).
        stbi_uc* Pixels = stbi_load_from_memory(Data, static_cast<int>(Size), &Width, &Height, &Channels, 4);
        if (Pixels == nullptr)
        {
            OutError = FormatText(FARO_TEXT("Assets", "ImagenMal", "No se pudo decodificar la imagen: {}."), stbi_failure_reason());
            return false;
        }
        Out = FTextureData::MakeRGBA8(static_cast<uint32>(Width), static_cast<uint32>(Height), reinterpret_cast<const uint32*>(Pixels));
        stbi_image_free(Pixels);
        return true;
    }

    bool LoadTextureFromFile(const std::filesystem::path& Path, FTextureData& Out, FString& OutError)
    {
        std::ifstream File(Path, std::ios::binary);
        if (!File)
        {
            OutError = FormatText(FARO_TEXT("Assets", "ImagenNoEsta", "No se encuentra la imagen «{}»."), FString(Path.u8string()));
            return false;
        }
        const std::vector<uint8> Bytes((std::istreambuf_iterator<char>(File)), std::istreambuf_iterator<char>());
        if (!LoadTextureFromMemory(Bytes.data(), Bytes.size(), Out, OutError))
        {
            OutError = FString::Printf("«{}»: {}", FString(Path.filename().u8string()), OutError);
            return false;
        }
        return true;
    }

    bool GenerateMipmaps(FTextureData& Texture)
    {
        if (!Texture.IsValid() || Texture.Mips.size() != 1 || Texture.Format != ETextureFormat::RGBA8)
        {
            return false;
        }
        const uint32 Count = ComputeFullMipCount(Texture.GetWidth(), Texture.GetHeight());
        Texture.Mips.reserve(Count);
        for (uint32 Level = 1; Level < Count; ++Level)
        {
            const FTextureMip& Source = Texture.Mips[Level - 1];
            FTextureMip Mip;
            Mip.Width = Source.Width > 1 ? Source.Width / 2 : 1;
            Mip.Height = Source.Height > 1 ? Source.Height / 2 : 1;
            Mip.RowPitch = Mip.Width * 4;
            Mip.Bytes.resize(static_cast<size_t>(Mip.RowPitch) * Mip.Height);
            // Filtro de caja: cada píxel nuevo es la media de su bloque de 2×2. Si una dimensión
            // del nivel anterior era impar o 1, se repite el último píxel en vez de salirse.
            for (uint32 Y = 0; Y < Mip.Height; ++Y)
            {
                const uint32 Y0 = Y * 2;
                const uint32 Y1 = Y0 + 1 < Source.Height ? Y0 + 1 : Y0;
                for (uint32 X = 0; X < Mip.Width; ++X)
                {
                    const uint32 X0 = X * 2;
                    const uint32 X1 = X0 + 1 < Source.Width ? X0 + 1 : X0;
                    for (uint32 Channel = 0; Channel < 4; ++Channel)
                    {
                        const auto Texel = [&](uint32 SX, uint32 SY) {
                            return static_cast<uint32>(Source.Bytes[static_cast<size_t>(SY) * Source.RowPitch + SX * 4 + Channel]);
                        };
                        const uint32 Sum = Texel(X0, Y0) + Texel(X1, Y0) + Texel(X0, Y1) + Texel(X1, Y1);
                        Mip.Bytes[static_cast<size_t>(Y) * Mip.RowPitch + X * 4 + Channel] = static_cast<uint8>((Sum + 2) / 4);
                    }
                }
            }
            Texture.Mips.push_back(std::move(Mip));
        }
        return true;
    }
}
