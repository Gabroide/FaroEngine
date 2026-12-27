// AssetThumbnail.cpp — ver AssetThumbnail.h.
#include "Content/AssetThumbnail.h"

#include <algorithm>
#include <cmath>

#include "Assets/AssetMesh.h"
#include "Assets/AssetPayloads.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr uint32 Opaque = 0xFF000000u;

        [[nodiscard]] FThumbnail MakeBlank(int32 Size, uint32 Back)
        {
            return {Size, std::vector<uint32>(static_cast<size_t>(Size) * static_cast<size_t>(Size), Back | Opaque)};
        }

        void Set(FThumbnail& Image, int32 X, int32 Y, uint32 Color)
        {
            if (X >= 0 && Y >= 0 && X < Image.Size && Y < Image.Size)
            {
                Image.Pixels[static_cast<size_t>(Y) * static_cast<size_t>(Image.Size) + static_cast<size_t>(X)] = Color | Opaque;
            }
        }

        void Fill(FThumbnail& Image, int32 Left, int32 Top, int32 Right, int32 Bottom, uint32 Color)
        {
            for (int32 Y = Top; Y < Bottom; ++Y)
            {
                for (int32 X = Left; X < Right; ++X)
                {
                    Set(Image, X, Y, Color);
                }
            }
        }

        void Frame(FThumbnail& Image, int32 Left, int32 Top, int32 Right, int32 Bottom, int32 Thickness, uint32 Color)
        {
            Fill(Image, Left, Top, Right, Top + Thickness, Color);
            Fill(Image, Left, Bottom - Thickness, Right, Bottom, Color);
            Fill(Image, Left, Top, Left + Thickness, Bottom, Color);
            Fill(Image, Right - Thickness, Top, Right, Bottom, Color);
        }

        [[nodiscard]] uint32 Shade(const FLinearColor& Color, float Light)
        {
            const auto Channel = [Light](float Value) { return static_cast<uint32>(std::clamp(Value * Light, 0.0f, 1.0f) * 255.0f + 0.5f); };
            return (Channel(Color.R) << 16) | (Channel(Color.G) << 8) | Channel(Color.B);
        }

        // Color medio de una textura: el de su nivel más pequeño. Blanco si no se puede saber (comprimidas).
        [[nodiscard]] FLinearColor AverageColor(const std::shared_ptr<const Renderer::FTextureData>& Texture)
        {
            if (Texture == nullptr || !Texture->IsValid() || Texture->Format != Renderer::ETextureFormat::RGBA8 || Texture->Mips.back().Bytes.size() < 4)
            {
                return {1.0f, 1.0f, 1.0f, 1.0f};
            }
            const std::vector<uint8>& Bytes = Texture->Mips.back().Bytes;
            return {Bytes[0] / 255.0f, Bytes[1] / 255.0f, Bytes[2] / 255.0f, 1.0f};
        }

        void DrawMesh(FThumbnail& Image, const Renderer::FMeshData& Mesh)
        {
            // Base de la vista: desde delante a la derecha y algo arriba, como el viewport al abrirse.
            const FVector3 ToEye = FVector3(0.75f, 0.5f, 0.45f).GetSafeNormal();
            const FVector3 Right = FVector3(-ToEye.Y, ToEye.X, 0.0f).GetSafeNormal();
            const FVector3 Up = FVector3::Cross(ToEye, Right).GetSafeNormal();
            const FVector3 Center = Mesh.GetBoundsCenter();
            const float Half = static_cast<float>(Image.Size) * 0.5f;
            const float Scale = Half * 0.92f / std::max(Mesh.GetBoundsRadius(), 1.e-4f);
            std::vector<float> Depth(Image.Pixels.size(), -1.e30f);
            for (const Renderer::FMeshSection& Section : Mesh.Sections)
            {
                FLinearColor Color{0.8f, 0.8f, 0.8f, 1.0f};
                if (Section.MaterialIndex >= 0 && static_cast<size_t>(Section.MaterialIndex) < Mesh.Materials.size())
                {
                    const Renderer::FMeshMaterialDesc& Material = Mesh.Materials[static_cast<size_t>(Section.MaterialIndex)];
                    const FLinearColor Average = AverageColor(Material.BaseColorTexture.Decoded);
                    Color = {Material.BaseColor.R * Average.R, Material.BaseColor.G * Average.G, Material.BaseColor.B * Average.B, 1.0f};
                }
                for (uint32 First = Section.FirstIndex; First + 2 < Section.FirstIndex + Section.IndexCount; First += 3)
                {
                    FVector3 World[3];
                    FVector3 Screen[3]; // X e Y en píxeles; Z, cercanía al ojo
                    for (uint32 Corner = 0; Corner < 3; ++Corner)
                    {
                        const float* const P = Mesh.Vertices[Mesh.Indices[First + Corner]].Position;
                        World[Corner] = FVector3(P[0], P[1], P[2]);
                        const FVector3 Local = World[Corner] - Center;
                        Screen[Corner] = FVector3(Half + FVector3::Dot(Local, Right) * Scale, Half - FVector3::Dot(Local, Up) * Scale,
                                                  FVector3::Dot(Local, ToEye));
                    }
                    const float Area = (Screen[1].X - Screen[0].X) * (Screen[2].Y - Screen[0].Y) - (Screen[2].X - Screen[0].X) * (Screen[1].Y - Screen[0].Y);
                    if (std::abs(Area) < 1.e-6f)
                    {
                        continue;
                    }
                    // Las dos caras se iluminan igual: una malla abierta no sale con agujeros negros.
                    const FVector3 Normal = FVector3::Cross(World[1] - World[0], World[2] - World[0]).GetSafeNormal();
                    const uint32 Pixel = Shade(Color, 0.35f + 0.65f * std::abs(FVector3::Dot(Normal, FVector3(0.5f, 0.2f, 0.84f))));
                    const int32 MinX = std::max(0, static_cast<int32>(std::floor(std::min({Screen[0].X, Screen[1].X, Screen[2].X}))));
                    const int32 MaxX = std::min(Image.Size - 1, static_cast<int32>(std::ceil(std::max({Screen[0].X, Screen[1].X, Screen[2].X}))));
                    const int32 MinY = std::max(0, static_cast<int32>(std::floor(std::min({Screen[0].Y, Screen[1].Y, Screen[2].Y}))));
                    const int32 MaxY = std::min(Image.Size - 1, static_cast<int32>(std::ceil(std::max({Screen[0].Y, Screen[1].Y, Screen[2].Y}))));
                    for (int32 Y = MinY; Y <= MaxY; ++Y)
                    {
                        for (int32 X = MinX; X <= MaxX; ++X)
                        {
                            const float Px = static_cast<float>(X) + 0.5f;
                            const float Py = static_cast<float>(Y) + 0.5f;
                            const float B = ((Px - Screen[0].X) * (Screen[2].Y - Screen[0].Y) - (Screen[2].X - Screen[0].X) * (Py - Screen[0].Y)) / Area;
                            const float C = ((Screen[1].X - Screen[0].X) * (Py - Screen[0].Y) - (Px - Screen[0].X) * (Screen[1].Y - Screen[0].Y)) / Area;
                            if (B < 0.0f || C < 0.0f || B + C > 1.0f)
                            {
                                continue;
                            }
                            const float Z = Screen[0].Z + B * (Screen[1].Z - Screen[0].Z) + C * (Screen[2].Z - Screen[0].Z);
                            float& Nearest = Depth[static_cast<size_t>(Y) * static_cast<size_t>(Image.Size) + static_cast<size_t>(X)];
                            if (Z > Nearest)
                            {
                                Nearest = Z;
                                Set(Image, X, Y, Pixel);
                            }
                        }
                    }
                }
            }
        }

        void DrawSphere(FThumbnail& Image, const FLinearColor& Color, uint32 Fore)
        {
            const float Half = static_cast<float>(Image.Size) * 0.5f;
            const float Radius = Half * 0.85f;
            for (int32 Y = 0; Y < Image.Size; ++Y)
            {
                for (int32 X = 0; X < Image.Size; ++X)
                {
                    const float Dx = (static_cast<float>(X) + 0.5f - Half) / Radius;
                    const float Dy = (static_cast<float>(Y) + 0.5f - Half) / Radius;
                    const float Square = Dx * Dx + Dy * Dy;
                    if (Square > 1.0f)
                    {
                        continue;
                    }
                    const float Dz = std::sqrt(1.0f - Square);
                    const float Light = std::max(0.0f, -0.45f * Dx - 0.6f * Dy + 0.66f * Dz);
                    // Borde del color del texto: un material del color del fondo también se distingue.
                    Set(Image, X, Y, Square > 0.93f ? Fore : Shade(Color, 0.3f + 0.8f * Light));
                }
            }
        }

        void DrawTexture(FThumbnail& Image, const Renderer::FTextureData& Texture)
        {
            // El nivel más pequeño que aún tenga detalle de sobra.
            size_t Level = 0;
            while (Level + 1 < Texture.Mips.size() &&
                   std::max(Texture.Mips[Level + 1].Width, Texture.Mips[Level + 1].Height) >= static_cast<uint32>(Image.Size))
            {
                ++Level;
            }
            const Renderer::FTextureMip& Mip = Texture.Mips[Level];
            const float Longest = static_cast<float>(std::max(Mip.Width, Mip.Height));
            const float Usable = static_cast<float>(Image.Size) * 0.92f;
            const auto Width = std::max(1, static_cast<int32>(Usable * static_cast<float>(Mip.Width) / Longest));
            const auto Height = std::max(1, static_cast<int32>(Usable * static_cast<float>(Mip.Height) / Longest));
            const int32 Left = (Image.Size - Width) / 2;
            const int32 Top = (Image.Size - Height) / 2;
            for (int32 Y = 0; Y < Height; ++Y)
            {
                for (int32 X = 0; X < Width; ++X)
                {
                    const size_t U = static_cast<size_t>(X) * Mip.Width / static_cast<size_t>(Width);
                    const size_t V = static_cast<size_t>(Y) * Mip.Height / static_cast<size_t>(Height);
                    const uint8* const Texel = Mip.Bytes.data() + V * Mip.RowPitch + U * 4;
                    const uint32 Checker = ((X / 6 + Y / 6) & 1) != 0 ? 200u : 120u; // cuadros donde es transparente
                    const auto Blend = [&](int32 Channel) { return (Texel[Channel] * Texel[3] + Checker * (255u - Texel[3])) / 255u; };
                    Set(Image, Left + X, Top + Y, (Blend(0) << 16) | (Blend(1) << 8) | Blend(2));
                }
            }
        }

        void DrawSound(FThumbnail& Image, const Audio::FSoundData& Sound, uint32 Fore)
        {
            const int32 Middle = Image.Size / 2;
            const size_t Columns = static_cast<size_t>(Image.Size);
            for (size_t X = 0; X < Columns; ++X)
            {
                const size_t Begin = Sound.Samples.size() * X / Columns;
                const size_t End = std::max(Begin + 1, Sound.Samples.size() * (X + 1) / Columns);
                int32 Peak = 0;
                for (size_t Index = Begin; Index < std::min(End, Sound.Samples.size()); ++Index)
                {
                    Peak = std::max(Peak, std::abs(static_cast<int32>(Sound.Samples[Index])));
                }
                const int32 Reach = Peak * (Middle - 4) / 32768;
                Fill(Image, static_cast<int32>(X), Middle - Reach, static_cast<int32>(X) + 1, Middle + Reach + 1, Fore);
            }
        }
    }

    FThumbnail MakeAssetThumbnail(const FAssetRegistry& Registry, const FGuid& Id, int32 Size, uint32 Back, uint32 Fore)
    {
        FThumbnail Image = MakeBlank(Size, Back);
        const FAssetLoader Loader = [&Registry](const FGuid& AssetId, FAsset& Out, FString& OutError) { return Registry.Load(AssetId, Out, OutError); };
        const FAssetInfo* const Info = Registry.Find(Id);
        FAsset Asset;
        FString Error;
        switch (Info != nullptr ? Info->Header.Type : EAssetType::Unknown)
        {
        case EAssetType::StaticMesh:
        {
            Renderer::FMeshData Mesh;
            std::vector<FString> Warnings;
            if (BuildRenderMesh(Id, Loader, Mesh, Warnings, Error))
            {
                DrawMesh(Image, Mesh);
                return Image;
            }
            break;
        }
        case EAssetType::Material:
        {
            FMaterialAssetData Material;
            if (Loader(Id, Asset, Error) && ReadMaterialPayload(Asset.Payload, Material, Error))
            {
                FLinearColor Color = Material.Desc.BaseColor;
                auto Texture = std::make_shared<Renderer::FTextureData>();
                FAsset TextureAsset;
                if (Material.BaseColorTexture.IsValid() && Loader(Material.BaseColorTexture, TextureAsset, Error) &&
                    ReadTexturePayload(TextureAsset.Payload, *Texture, Error))
                {
                    const FLinearColor Average = AverageColor(Texture);
                    Color = {Color.R * Average.R, Color.G * Average.G, Color.B * Average.B, 1.0f};
                }
                DrawSphere(Image, Color, Fore);
                return Image;
            }
            break;
        }
        case EAssetType::Texture:
        {
            Renderer::FTextureData Texture;
            if (Loader(Id, Asset, Error) && ReadTexturePayload(Asset.Payload, Texture, Error))
            {
                if (Texture.Format == Renderer::ETextureFormat::RGBA8)
                {
                    DrawTexture(Image, Texture);
                }
                else
                {
                    // Comprimida: solo la GPU sabe leerla. Un tablero dice «textura» sin inventar la imagen.
                    const int32 Cell = std::max(1, Size / 4);
                    for (int32 Index = 0; Index < 16; Index += 1)
                    {
                        const int32 X = Index % 4;
                        const int32 Y = Index / 4;
                        if ((X + Y) % 2 == 0)
                        {
                            Fill(Image, X * Cell, Y * Cell, (X + 1) * Cell, (Y + 1) * Cell, Fore);
                        }
                    }
                }
                return Image;
            }
            break;
        }
        case EAssetType::Sound:
        {
            Audio::FSoundData Stored;
            Audio::FSoundData Sound;
            if (Loader(Id, Asset, Error) && ReadSoundPayload(Asset.Payload, Stored, Error) && Audio::DecodeSound(Stored, Sound, Error))
            {
                DrawSound(Image, Sound, Fore);
                return Image;
            }
            break;
        }
        case EAssetType::SoundCue:
        {
            // Un origen que se reparte en tres: "de aquí sale uno de estos sonidos".
            const int32 Unit = std::max(1, Size / 16);
            Fill(Image, Unit * 2, Unit * 7, Unit * 5, Unit * 9, Fore);
            Fill(Image, Unit * 5, Unit * 3, Unit * 6, Unit * 13, Fore);
            for (const int32 Row : {3, 7, 11})
            {
                Fill(Image, Unit * 6, Unit * Row, Unit * 9, Unit * (Row + 1), Fore);
                Fill(Image, Unit * 9, Unit * (Row - 1), Unit * 14, Unit * (Row + 2), Fore);
            }
            return Image;
        }
        case EAssetType::Graph:
        {
            // Dos nodos unidos por un cable.
            const int32 Unit = std::max(1, Size / 16);
            Frame(Image, Unit, Unit * 2, Unit * 7, Unit * 7, Unit, Fore);
            Frame(Image, Unit * 9, Unit * 9, Unit * 15, Unit * 14, Unit, Fore);
            Fill(Image, Unit * 7, Unit * 4, Unit * 12, Unit * 5, Fore);
            Fill(Image, Unit * 11, Unit * 4, Unit * 12, Unit * 9, Fore);
            return Image;
        }
        case EAssetType::Widget:
        {
            // Una ventana con su barra de título y dos botones.
            const int32 Unit = std::max(1, Size / 16);
            Frame(Image, Unit, Unit * 2, Unit * 15, Unit * 14, Unit, Fore);
            Fill(Image, Unit, Unit * 2, Unit * 15, Unit * 5, Fore);
            Fill(Image, Unit * 4, Unit * 7, Unit * 12, Unit * 9, Fore);
            Fill(Image, Unit * 4, Unit * 10, Unit * 12, Unit * 12, Fore);
            return Image;
        }
        case EAssetType::AnimStateMachine:
        {
            // Tres estados en triángulo, unidos.
            const int32 Unit = std::max(1, Size / 16);
            Fill(Image, Unit * 5, Unit, Unit * 11, Unit * 5, Fore);
            Frame(Image, Unit, Unit * 10, Unit * 7, Unit * 15, Unit, Fore);
            Frame(Image, Unit * 9, Unit * 10, Unit * 15, Unit * 15, Unit, Fore);
            Fill(Image, Unit * 5, Unit * 5, Unit * 6, Unit * 10, Fore);
            Fill(Image, Unit * 10, Unit * 5, Unit * 11, Unit * 10, Fore);
            Fill(Image, Unit * 7, Unit * 12, Unit * 9, Unit * 13, Fore);
            return Image;
        }
        case EAssetType::LevelSequence:
        {
            // Una línea de tiempo: dos pistas con claves y el cursor.
            const int32 Unit = std::max(1, Size / 16);
            Fill(Image, Unit, Unit * 5, Unit * 15, Unit * 6, Fore);
            Fill(Image, Unit, Unit * 11, Unit * 15, Unit * 12, Fore);
            Fill(Image, Unit * 2, Unit * 4, Unit * 5, Unit * 7, Fore);
            Fill(Image, Unit * 11, Unit * 4, Unit * 14, Unit * 7, Fore);
            Fill(Image, Unit * 5, Unit * 10, Unit * 8, Unit * 13, Fore);
            Fill(Image, Unit * 8, Unit, Unit * 9, Unit * 15, Fore);
            return Image;
        }
        case EAssetType::ParticleSystem:
        {
            // Partículas que suben, cada vez más pequeñas.
            const int32 Unit = std::max(1, Size / 16);
            Fill(Image, Unit * 6, Unit * 11, Unit * 10, Unit * 15, Fore);
            Fill(Image, Unit * 3, Unit * 7, Unit * 6, Unit * 10, Fore);
            Fill(Image, Unit * 10, Unit * 6, Unit * 13, Unit * 9, Fore);
            Fill(Image, Unit * 7, Unit * 3, Unit * 9, Unit * 5, Fore);
            Fill(Image, Unit * 4, Unit, Unit * 5, Unit * 2, Fore);
            Fill(Image, Unit * 12, Unit * 2, Unit * 13, Unit * 3, Fore);
            return Image;
        }
        case EAssetType::Unknown: break;
        }
        Frame(Image, 0, 0, Size, Size, 2, Fore);
        for (int32 Index = 0; Index < Size; ++Index)
        {
            Fill(Image, Index - 1, Index - 1, Index + 1, Index + 1, Fore);
            Fill(Image, Size - Index - 1, Index - 1, Size - Index + 1, Index + 1, Fore);
        }
        return Image;
    }

    FThumbnail MakeFolderThumbnail(int32 Size, uint32 Back, uint32 Fore)
    {
        FThumbnail Image = MakeBlank(Size, Back);
        const int32 Unit = std::max(1, Size / 16);
        Fill(Image, Unit * 2, Unit * 3, Unit * 7, Unit * 5, Fore); // pestaña
        Frame(Image, Unit * 2, Unit * 4, Unit * 14, Unit * 13, std::max(2, Unit), Fore);
        return Image;
    }

    FThumbnail MakeFileThumbnail(int32 Size, uint32 Back, uint32 Fore)
    {
        FThumbnail Image = MakeBlank(Size, Back);
        const int32 Unit = std::max(1, Size / 16);
        Frame(Image, Unit * 4, Unit * 2, Unit * 12, Unit * 14, std::max(2, Unit / 2), Fore);
        for (int32 Line = 0; Line < 4; ++Line)
        {
            Fill(Image, Unit * 6, Unit * (5 + Line * 2), Unit * 10, Unit * (5 + Line * 2) + std::max(1, Unit / 2), Fore);
        }
        return Image;
    }
}
