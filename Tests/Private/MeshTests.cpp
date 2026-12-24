// MeshTests.cpp — pruebas de la etapa 04B: texturas (stb_image, DDS, mipmaps), importación de
// mallas (glTF y OBJ), materiales e instancias, cámaras y dibujo de una malla texturizada con WARP.
//
// Las mallas de prueba se escriben en una carpeta temporal desde aquí mismo: así cada prueba
// controla exactamente la geometría, la textura y los ejes, y no depende de archivos externos
// (salvo la muestra de Content/Meshes, que se prueba aparte porque es la que ve el usuario).
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "Camera.h"
#include "Material.h"
#include "MeshData.h"
#include "MeshScene.h"
#include "Paths.h"
#include "RenderDevice.h"
#include "ShaderLibrary.h"
#include "TestFramework.h"
#include "TextureData.h"

using namespace Faro;
using namespace Faro::Renderer;

namespace
{
    constexpr uint32 Size = 64;

    [[nodiscard]] std::filesystem::path MakeTempDir(const wchar_t* Name)
    {
        const std::filesystem::path Dir = std::filesystem::temp_directory_path() / Name;
        std::error_code Error;
        std::filesystem::remove_all(Dir, Error);
        std::filesystem::create_directories(Dir, Error);
        return Dir;
    }

    void WriteFile(const std::filesystem::path& Path, std::string_view Content)
    {
        std::ofstream File(Path, std::ios::binary);
        File.write(Content.data(), static_cast<std::streamsize>(Content.size()));
    }

    [[nodiscard]] std::string Base64(const std::string& Bytes)
    {
        static constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string Out;
        size_t Index = 0;
        for (; Index + 2 < Bytes.size(); Index += 3)
        {
            const uint32 V = (static_cast<uint8>(Bytes[Index]) << 16) | (static_cast<uint8>(Bytes[Index + 1]) << 8) |
                             static_cast<uint8>(Bytes[Index + 2]);
            Out += {Alphabet[(V >> 18) & 63], Alphabet[(V >> 12) & 63], Alphabet[(V >> 6) & 63], Alphabet[V & 63]};
        }
        if (Index + 1 == Bytes.size())
        {
            const uint32 V = static_cast<uint8>(Bytes[Index]) << 16;
            Out += {Alphabet[(V >> 18) & 63], Alphabet[(V >> 12) & 63], '=', '='};
        }
        else if (Index + 2 == Bytes.size())
        {
            const uint32 V = (static_cast<uint8>(Bytes[Index]) << 16) | (static_cast<uint8>(Bytes[Index + 1]) << 8);
            Out += {Alphabet[(V >> 18) & 63], Alphabet[(V >> 12) & 63], Alphabet[(V >> 6) & 63], '='};
        }
        return Out;
    }

    template <typename T>
    void Append(std::string& Out, const T& Value)
    {
        Out.append(reinterpret_cast<const char*>(&Value), sizeof(T));
    }

    // BMP de 24 bits de W×1 píxeles (lo decodifica stb_image): la imagen más simple de escribir.
    [[nodiscard]] std::string MakeBmpRow(const std::vector<FColor>& Pixels)
    {
        const uint32 Width = static_cast<uint32>(Pixels.size());
        const uint32 RowBytes = (Width * 3 + 3) & ~3u;
        std::string Bmp = "BM";
        Append(Bmp, static_cast<uint32>(54 + RowBytes));
        Append(Bmp, static_cast<uint32>(0));
        Append(Bmp, static_cast<uint32>(54));
        Append(Bmp, static_cast<uint32>(40));
        Append(Bmp, static_cast<int32>(Width));
        Append(Bmp, static_cast<int32>(1));
        Append(Bmp, static_cast<uint16>(1));
        Append(Bmp, static_cast<uint16>(24));
        for (int Zero = 0; Zero < 6; ++Zero)
        {
            Append(Bmp, static_cast<uint32>(0));
        }
        for (const FColor& Pixel : Pixels)
        {
            Bmp += {static_cast<char>(Pixel.B), static_cast<char>(Pixel.G), static_cast<char>(Pixel.R)};
        }
        Bmp.append(RowBytes - Width * 3, '\0');
        return Bmp;
    }

    // Cabecera DDS mínima (124 bytes + firma) con un formato de píxel dado por máscaras o FourCC.
    [[nodiscard]] std::string MakeDdsHeader(uint32 Width, uint32 Height, uint32 MipCount, uint32 PfFlags, uint32 FourCC, uint32 BitCount,
                                            uint32 RMask, uint32 GMask, uint32 BMask, uint32 AMask)
    {
        std::string Dds = "DDS ";
        Append(Dds, static_cast<uint32>(124));
        Append(Dds, static_cast<uint32>(0x1 | 0x2 | 0x4 | 0x1000 | 0x20000)); // CAPS|HEIGHT|WIDTH|PIXELFORMAT|MIPMAPCOUNT
        Append(Dds, Height);
        Append(Dds, Width);
        Append(Dds, static_cast<uint32>(0));
        Append(Dds, static_cast<uint32>(0));
        Append(Dds, MipCount);
        for (int Reserved = 0; Reserved < 11; ++Reserved)
        {
            Append(Dds, static_cast<uint32>(0));
        }
        Append(Dds, static_cast<uint32>(32));
        Append(Dds, PfFlags);
        Append(Dds, FourCC);
        Append(Dds, BitCount);
        Append(Dds, RMask);
        Append(Dds, GMask);
        Append(Dds, BMask);
        Append(Dds, AMask);
        for (int Caps = 0; Caps < 5; ++Caps)
        {
            Append(Dds, static_cast<uint32>(0));
        }
        return Dds;
    }

    bool InitWarp(FRenderDevice& Device)
    {
        FRenderDeviceDesc Desc;
        Desc.bUseWarp = true;
        Desc.bDebugLayer = true;
        return Device.Initialize(Desc);
    }

    [[nodiscard]] const FColor& At(const TArray<FColor>& Pixels, uint32 X, uint32 Y) { return Pixels[static_cast<size_t>(Y) * Size + X]; }

    // glTF de un cuadrado de 2×2 m mirando a +Z (la parte delantera del modelo en glTF), con
    // búfer y textura incrustados en base64. Textura de 4×1: dos texels rojos y dos verdes, así
    // la mitad izquierda del cuadrado (u < 0,5) es roja y la derecha verde.
    [[nodiscard]] std::string MakeQuadGltf()
    {
        std::string Bin;
        const float Positions[] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0};
        const float Normals[] = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
        const float UVs[] = {0, 1, 1, 1, 1, 0, 0, 0};
        const uint16 Indices[] = {0, 1, 2, 0, 2, 3}; // antihorario visto desde +Z (regla de glTF)
        Bin.append(reinterpret_cast<const char*>(Positions), sizeof(Positions));
        Bin.append(reinterpret_cast<const char*>(Normals), sizeof(Normals));
        Bin.append(reinterpret_cast<const char*>(UVs), sizeof(UVs));
        Bin.append(reinterpret_cast<const char*>(Indices), sizeof(Indices));
        const FColor Red(255, 0, 0);
        const FColor Green(0, 255, 0);
        const std::string Bmp = MakeBmpRow({Red, Red, Green, Green});
        return R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
               R"("buffers":[{"byteLength":)" +
               std::to_string(Bin.size()) + R"(,"uri":"data:application/octet-stream;base64,)" + Base64(Bin) +
               R"("}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":48},{"buffer":0,"byteOffset":48,"byteLength":48},)"
               R"({"buffer":0,"byteOffset":96,"byteLength":32},{"buffer":0,"byteOffset":128,"byteLength":12}],)"
               R"("accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[-1,-1,0],"max":[1,1,0]},)"
               R"({"bufferView":1,"componentType":5126,"count":4,"type":"VEC3"},)"
               R"({"bufferView":2,"componentType":5126,"count":4,"type":"VEC2"},)"
               R"({"bufferView":3,"componentType":5123,"count":6,"type":"SCALAR"}],)"
               R"("meshes":[{"name":"Cuadrado","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],)"
               R"("materials":[{"name":"RojoVerde","pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicFactor":0,"roughnessFactor":1}}],)"
               R"("textures":[{"source":0}],"images":[{"uri":"data:image/bmp;base64,)" +
               Base64(Bmp) + R"("}]})";
    }
}

// ================================================================== Texturas
FARO_TEST(Texture, MipmapsPromedianBloques)
{
    // 4×2: columnas de 0, 100, 200 y 40 en el canal rojo (fila de arriba) y el doble abajo.
    const uint32 Pixels[8] = {0xFF000000u, 0xFF000064u, 0xFF0000C8u, 0xFF000028u,
                              0xFF000000u, 0xFF0000C8u, 0xFF0000FFu, 0xFF000050u};
    FTextureData Texture = FTextureData::MakeRGBA8(4, 2, Pixels);
    FARO_EXPECT(GenerateMipmaps(Texture));
    FARO_EXPECT(Texture.Mips.size() == 3); // 4×2, 2×1, 1×1
    FARO_EXPECT(ComputeFullMipCount(4, 2) == 3 && ComputeFullMipCount(1, 1) == 1 && ComputeFullMipCount(256, 128) == 9);
    if (Texture.Mips.size() == 3)
    {
        FARO_EXPECT(Texture.Mips[1].Width == 2 && Texture.Mips[1].Height == 1);
        // (0 + 100 + 0 + 200) / 4 = 75; (200 + 40 + 255 + 80) / 4 = 143,75 → 144 (redondeo).
        FARO_EXPECT(Texture.Mips[1].Bytes[0] == 75);
        FARO_EXPECT(Texture.Mips[1].Bytes[4] == 144);
        FARO_EXPECT(Texture.Mips[1].Bytes[3] == 255); // el alfa opaco sigue opaco
        FARO_EXPECT(Texture.Mips[2].Width == 1 && Texture.Mips[2].Height == 1);
        FARO_EXPECT(Texture.Mips[2].Bytes[0] == 110); // (75 + 144 + 75 + 144) / 4 = 109,5 → 110
    }
    // Una segunda llamada no hace nada: ya tiene su cadena.
    FARO_EXPECT(!GenerateMipmaps(Texture));
}

FARO_TEST(Texture, DdsSinComprimirConMipmaps)
{
    // BGRA (máscaras de A8R8G8B8) de 4×4 con 3 niveles: 16 + 4 + 1 píxeles.
    std::string Dds = MakeDdsHeader(4, 4, 3, 0x40 | 0x1, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
    for (int Pixel = 0; Pixel < 21; ++Pixel)
    {
        Dds += {static_cast<char>(10), static_cast<char>(20), static_cast<char>(30), static_cast<char>(40)}; // B, G, R, A
    }
    FTextureData Texture;
    FString Error;
    FARO_EXPECT(LoadTextureFromMemory(reinterpret_cast<const uint8*>(Dds.data()), Dds.size(), Texture, Error));
    FARO_EXPECT(Texture.Format == ETextureFormat::RGBA8);
    FARO_EXPECT(Texture.Mips.size() == 3);
    if (!Texture.Mips.empty())
    {
        // Se reordena a R, G, B, A.
        FARO_EXPECT(Texture.Mips[0].Bytes[0] == 30 && Texture.Mips[0].Bytes[1] == 20 && Texture.Mips[0].Bytes[2] == 10);
        FARO_EXPECT(Texture.Mips[0].Bytes[3] == 40);
    }
    // Truncado: falta el último nivel.
    Dds.resize(Dds.size() - 4);
    FARO_EXPECT(!LoadTextureFromMemory(reinterpret_cast<const uint8*>(Dds.data()), Dds.size(), Texture, Error));
    FARO_EXPECT(Error.Contains("truncado"));
}

FARO_TEST(Texture, DdsComprimidoBC1SeSubeALaGpu)
{
    // DXT1 de 8×8 con 4 niveles: 4 bloques + 1 + 1 + 1 (los niveles menores de 4×4 ocupan un bloque).
    std::string Dds = MakeDdsHeader(8, 8, 4, 0x4, 0x31545844 /* "DXT1" */, 0, 0, 0, 0, 0);
    Dds.append(7 * 8, '\x55');
    FTextureData Texture;
    FString Error;
    FARO_EXPECT(LoadTextureFromMemory(reinterpret_cast<const uint8*>(Dds.data()), Dds.size(), Texture, Error));
    FARO_EXPECT(Texture.Format == ETextureFormat::BC1);
    FARO_EXPECT(Texture.Mips.size() == 4);
    if (Texture.Mips.size() == 4)
    {
        FARO_EXPECT(Texture.Mips[0].Bytes.size() == 32 && Texture.Mips[0].RowPitch == 16);
        FARO_EXPECT(Texture.Mips[3].Width == 1 && Texture.Mips[3].Bytes.size() == 8);
    }
    FARO_EXPECT(!GenerateMipmaps(Texture)); // comprimida: no se promedia en la CPU

    FRenderDevice Device;
    FARO_EXPECT(InitWarp(Device));
    FTexture2D Gpu;
    FARO_EXPECT(Gpu.Create(Device.GetDevice(), Texture));
    FARO_EXPECT(Gpu.GetMipCount() == 4);
}

FARO_TEST(Texture, PngDeLaMuestra)
{
    const std::filesystem::path Path = FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra_Torre.png";
    FTextureData Texture;
    FString Error;
    FARO_EXPECT(LoadTextureFromFile(Path, Texture, Error));
    FARO_EXPECT(Texture.GetWidth() == 128 && Texture.GetHeight() == 256);
    if (Texture.IsValid())
    {
        // Arriba del todo, franja roja: (196, 36, 40).
        const uint8* Pixel = Texture.Mips[0].Bytes.data() + 64 * 4;
        FARO_EXPECT(Pixel[0] == 196 && Pixel[1] == 36 && Pixel[2] == 40 && Pixel[3] == 255);
    }
    FARO_EXPECT(!LoadTextureFromFile(Path.parent_path() / L"NoExiste.png", Texture, Error));
    const char Junk[] = "esto no es una imagen";
    FARO_EXPECT(!LoadTextureFromMemory(reinterpret_cast<const uint8*>(Junk), sizeof(Junk), Texture, Error));
}

// ================================================================== Mallas
FARO_TEST(Mesh, ConversionDeEjes)
{
    // glTF/OBJ: +Y arriba, delante = +Z, +X a la izquierda del modelo. Motor: X delante, Y derecha, Z arriba.
    FARO_EXPECT(ConvertRightHandedYUp(0, 1, 0).Equals({0, 0, 1}));  // arriba sigue arriba
    FARO_EXPECT(ConvertRightHandedYUp(0, 0, 1).Equals({1, 0, 0}));  // delante → X
    FARO_EXPECT(ConvertRightHandedYUp(1, 0, 0).Equals({0, -1, 0})); // +X de glTF → izquierda del motor
}

FARO_TEST(Mesh, ObjConMaterialesYCarasNegativas)
{
    const std::filesystem::path Dir = MakeTempDir(L"FaroMeshObj");
    WriteFile(Dir / "colores.mtl", "newmtl Rojo\nKd 1 0 0\nNs 98\nmap_Kd texturas\\rojo.png\n\nnewmtl Azul\nKd 0 0 1\nPm 1\nPr 0.25\n");
    const std::string Obj = "# cuadrado de 1×1 en el plano XY de OBJ\n"
                            "mtllib colores.mtl\n"
                            "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
                            "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
                            "usemtl Rojo\nf 1/1 2/2 3/3\n"
                            "usemtl Azul\nf 1/1 3/3 4/4\n"
                            "usemtl Rojo\nf -4/-4 -2/-2 -1/-1\n";
    WriteFile(Dir / "cuadrado.obj", Obj);
    FMeshData Mesh;
    FString Error;
    FARO_EXPECT(ImportMesh(Dir / "cuadrado.obj", Mesh, Error));
    FARO_EXPECT(Mesh.Name == FString("cuadrado"));
    FARO_EXPECT(Mesh.Vertices.size() == 4); // las caras comparten vértices idénticos
    FARO_EXPECT(Mesh.GetTriangleCount() == 3);
    FARO_EXPECT(Mesh.Materials.size() == 2);
    FARO_EXPECT(Mesh.Sections.size() == 2);
    if (Mesh.Sections.size() == 2 && Mesh.Materials.size() == 2 && Mesh.Vertices.size() == 4)
    {
        // Las dos caras rojas van juntas en una sección (un solo dibujo por material).
        FARO_EXPECT(Mesh.Sections[0].MaterialIndex == 0 && Mesh.Sections[0].IndexCount == 6);
        FARO_EXPECT(Mesh.Sections[1].MaterialIndex == 1 && Mesh.Sections[1].IndexCount == 3);
        FARO_EXPECT_NEAR(Mesh.Materials[0].Roughness, std::sqrt(2.0f / 100.0f), 1e-4f);
        FARO_EXPECT(Mesh.Materials[0].BaseColorTexture.Path == Dir / "texturas" / "rojo.png");
        FARO_EXPECT_NEAR(Mesh.Materials[1].Metallic, 1.0f);
        FARO_EXPECT_NEAR(Mesh.Materials[1].Roughness, 0.25f);
        // v 1 0 0 (1 m a la +X de OBJ) → 100 cm hacia -Y del motor.
        FARO_EXPECT(FVector3(Mesh.Vertices[1].Position[0], Mesh.Vertices[1].Position[1], Mesh.Vertices[1].Position[2]).Equals({0, -100, 0}));
        // vt 0 0 (abajo en OBJ) → v = 1 en Direct3D.
        FARO_EXPECT_NEAR(Mesh.Vertices[0].UV[1], 1.0f);
        // Sin "vn": normales calculadas. El cuadrado mira a +Z de OBJ = +X del motor.
        FARO_EXPECT(FVector3(Mesh.Vertices[0].Normal[0], Mesh.Vertices[0].Normal[1], Mesh.Vertices[0].Normal[2]).Equals({1, 0, 0}, 1e-3f));
        FARO_EXPECT_NEAR(std::fabs(Mesh.Vertices[0].Tangent[3]), 1.0f);
        FARO_EXPECT(Mesh.BoundsMin.Equals({0, -100, 0}) && Mesh.BoundsMax.Equals({0, 0, 100}));
    }

    // Errores con número de línea, sin bloquearse.
    FARO_EXPECT(!ImportObjFromText("v 0 0 0\nf 1 2 3\n", Dir, Mesh, Error));
    FARO_EXPECT(Error.Contains("2"));
    FARO_EXPECT(!ImportObjFromText("v 0 0 x\n", Dir, Mesh, Error));
    FARO_EXPECT(!ImportMesh(Dir / "malla.fbx", Mesh, Error));
}

FARO_TEST(Mesh, GltfIncrustadoConTexturaYEjes)
{
    const std::filesystem::path Dir = MakeTempDir(L"FaroMeshGltf");
    WriteFile(Dir / "cuadrado.gltf", MakeQuadGltf());
    FMeshData Mesh;
    FString Error;
    FARO_EXPECT(ImportGltf(Dir / "cuadrado.gltf", Mesh, Error));
    FARO_EXPECT(Mesh.Vertices.size() == 4 && Mesh.Indices.size() == 6 && Mesh.Sections.size() == 1);
    FARO_EXPECT(Mesh.Materials.size() == 1);
    if (Mesh.Vertices.size() == 4 && Mesh.Materials.size() == 1)
    {
        // (1, -1, 0) m → (0, -100, -100) cm.
        FARO_EXPECT(FVector3(Mesh.Vertices[1].Position[0], Mesh.Vertices[1].Position[1], Mesh.Vertices[1].Position[2])
                        .Equals({0, -100, -100}));
        FARO_EXPECT(FVector3(Mesh.Vertices[0].Normal[0], Mesh.Vertices[0].Normal[1], Mesh.Vertices[0].Normal[2]).Equals({1, 0, 0}));
        FARO_EXPECT(Mesh.Materials[0].Name == FString("RojoVerde"));
        FARO_EXPECT(Mesh.Materials[0].BaseColorTexture.EmbeddedBytes.size() > 54); // el BMP incrustado
        FARO_EXPECT_NEAR(Mesh.Materials[0].Metallic, 0.0f);
        // La tangente apunta hacia +U (de la columna roja a la verde): +X de glTF = -Y del motor.
        FARO_EXPECT(FVector3(Mesh.Vertices[0].Tangent[0], Mesh.Vertices[0].Tangent[1], Mesh.Vertices[0].Tangent[2]).Equals({0, -1, 0}, 1e-3f));
    }
    FARO_EXPECT(!ImportGltf(Dir / "no_existe.gltf", Mesh, Error));
    WriteFile(Dir / "roto.gltf", "{\"asset\":{\"version\":\"2.0\"},\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":7}}]}]}");
    FARO_EXPECT(!ImportGltf(Dir / "roto.gltf", Mesh, Error));
    FARO_EXPECT(!Error.IsEmpty());
}

FARO_TEST(Mesh, MuestraDelContenido)
{
    FMeshData Mesh;
    FString Error;
    FARO_EXPECT(ImportMesh(FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf", Mesh, Error));
    FARO_EXPECT(Mesh.Sections.size() == 3 && Mesh.Materials.size() == 3);
    if (Mesh.Materials.size() == 3)
    {
        FARO_EXPECT(Mesh.Materials[0].Name == FString("Torre") && Mesh.Materials[0].BaseColorTexture.IsSet());
        FARO_EXPECT(Mesh.Materials[1].Name == FString("Linterna") && Mesh.Materials[1].Emissive.R > 0.0f);
        FARO_EXPECT(Mesh.Materials[2].Name == FString("Cubierta") && Mesh.Materials[2].Metallic > 0.5f);
    }
    // El faro mide 2,75 m de alto: en el motor, a lo largo de Z y en centímetros.
    FARO_EXPECT_NEAR(Mesh.BoundsMin.Z, 0.0f, 0.01f);
    FARO_EXPECT_NEAR(Mesh.BoundsMax.Z, 275.0f, 0.01f);
    FARO_EXPECT_NEAR(Mesh.BoundsMax.X, 50.0f, 0.01f);
}

// ================================================================== Materiales
FARO_TEST(Material, InstanciasHeredanYSobrescriben)
{
    FMaterial Base;
    Base.Defaults.Roughness = 0.7f;
    Base.Defaults.BaseColor = {0.5f, 0.5f, 0.5f, 1.0f};
    FMaterialInstance Metal(&Base, FString("MI_Metal"));
    FARO_EXPECT(Metal.SetScalar("Metallic", 1.0f));
    FARO_EXPECT(Metal.SetScalar("Roughness", 0.2f));
    FMaterialInstance RedMetal(&Metal, FString("MI_MetalRojo"));
    FARO_EXPECT(RedMetal.SetVector("BaseColor", {1, 0, 0, 1}));
    FARO_EXPECT(RedMetal.GetBaseMaterial() == &Base);

    const FMaterialParameters Params = RedMetal.Resolve();
    FARO_EXPECT_NEAR(Params.Metallic, 1.0f);    // del padre
    FARO_EXPECT_NEAR(Params.Roughness, 0.2f);   // del padre, que tapa al base
    FARO_EXPECT_NEAR(Params.BaseColor.R, 1.0f); // propio
    FARO_EXPECT_NEAR(Params.NormalScale, 1.0f); // del material base
    FARO_EXPECT(Params.Textures[0] == nullptr);

    // Nombres desconocidos: se rechazan sin cambiar nada.
    FARO_EXPECT(!RedMetal.SetScalar("Brillo", 3.0f));
    FARO_EXPECT(!RedMetal.SetVector("Metallic", {1, 1, 1, 1}));
    float Unused = 0.0f;
    FARO_EXPECT(!RedMetal.GetScalar("Brillo", Unused));

    // Cambiar el padre se nota en el hijo; quitar las sobrescrituras vuelve a heredar.
    Base.Defaults.BaseColor = {0, 0, 1, 1};
    FARO_EXPECT(RedMetal.HasOverride("BaseColor"));
    RedMetal.ClearOverrides();
    FARO_EXPECT(!RedMetal.HasOverride("BaseColor"));
    FARO_EXPECT_NEAR(RedMetal.Resolve().BaseColor.B, 1.0f);

    // Una textura sobrescrita a "ninguna" tapa la del padre.
    FTexture2D Texture;
    Metal.SetTexture(EMaterialTextureSlot::Normal, &Texture);
    FARO_EXPECT(RedMetal.GetTexture(EMaterialTextureSlot::Normal) == &Texture);
    RedMetal.SetTexture(EMaterialTextureSlot::Normal, nullptr);
    FARO_EXPECT(RedMetal.GetTexture(EMaterialTextureSlot::Normal) == nullptr);
}

// ================================================================== Cámaras
FARO_TEST(Camera, PerspectivaYOrtografica)
{
    FCamera Camera;
    Camera.Position = {-500, 0, 0}; // mirando a +X (yaw 0)
    Camera.NearZ = 10.0f;
    Camera.FarZ = 1000.0f;
    // El punto al que se mira cae en el centro de la pantalla.
    FVector4 Clip = Camera.GetViewProjection(1.0f).TransformVector4({0, 0, 0, 1});
    FARO_EXPECT_NEAR(Clip.X / Clip.W, 0.0f);
    FARO_EXPECT_NEAR(Clip.Y / Clip.W, 0.0f);
    // +Y del mundo (derecha) queda a la derecha de la pantalla y +Z arriba.
    Clip = Camera.GetViewProjection(1.0f).TransformVector4({0, 100, 100, 1});
    FARO_EXPECT(Clip.X / Clip.W > 0.0f && Clip.Y / Clip.W > 0.0f);
    // Profundidad 0 en el plano cercano y 1 en el lejano.
    Clip = Camera.GetViewProjection(1.0f).TransformVector4({-490, 0, 0, 1});
    FARO_EXPECT_NEAR(Clip.Z / Clip.W, 0.0f, 1e-3f);
    Clip = Camera.GetViewProjection(1.0f).TransformVector4({500, 0, 0, 1});
    FARO_EXPECT_NEAR(Clip.Z / Clip.W, 1.0f, 1e-3f);

    // Ortográfica: el tamaño no depende de la distancia. Medio alto visible = borde de la pantalla.
    Camera.Projection = ECameraProjection::Orthographic;
    Camera.OrthoHeight = 200.0f;
    const FMatrix44 Ortho = Camera.GetViewProjection(2.0f);
    for (const float Depth : {0.0f, 400.0f})
    {
        Clip = Ortho.TransformVector4({Depth, 200, 100, 1});
        FARO_EXPECT_NEAR(Clip.W, 1.0f);
        FARO_EXPECT_NEAR(Clip.X, 1.0f); // 200 de ancho a cada lado con aspecto 2
        FARO_EXPECT_NEAR(Clip.Y, 1.0f);
    }
}

FARO_TEST(Camera, OrbitaEncuadraYGira)
{
    FOrbitCamera Orbit;
    Orbit.Frame({0, 0, 100}, 100.0f, 60.0f);
    Orbit.Yaw = 180.0f;
    Orbit.Pitch = 0.0f;
    FCamera Camera;
    Orbit.Apply(Camera);
    // Yaw 180: la cámara está delante del objeto (+X) y lo mira.
    FARO_EXPECT(Camera.Position.X > 100.0f);
    FARO_EXPECT(Camera.GetForward().Equals({-1, 0, 0}, 1e-4f));
    // La esfera cabe: radio / distancia = sen(30°) / 1,1.
    FARO_EXPECT_NEAR(100.0f / Orbit.Distance, 0.5f / 1.1f, 1e-4f);
    // Subir el yaw rodea el objeto hacia la izquierda de la cámara.
    const FVector3 Before = Camera.Position;
    const FVector3 Right = Camera.GetRight();
    Orbit.Orbit(10.0f, 0.0f);
    Orbit.Apply(Camera);
    FARO_EXPECT(FVector3::Dot(Camera.Position - Before, Right) < 0.0f);
    // El cabeceo se limita para no dar la vuelta por encima.
    Orbit.Orbit(0.0f, 500.0f);
    FARO_EXPECT(Orbit.Pitch <= 89.0f);
    // Acercar y alejar con límites.
    const float Distance = Orbit.Distance;
    Orbit.Zoom(0.5f);
    FARO_EXPECT_NEAR(Orbit.Distance, Distance * 0.5f, 1e-3f);
    Orbit.Zoom(1e-6f);
    FARO_EXPECT_NEAR(Orbit.Distance, Orbit.MinDistance);
}

// ================================================================== Dibujo con WARP
FARO_TEST(Renderer, MallaGltfTexturizadaSeDibuja)
{
    const std::filesystem::path Dir = MakeTempDir(L"FaroMeshDraw");
    WriteFile(Dir / "cuadrado.gltf", MakeQuadGltf());
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    FMeshScene Scene;
    FString Error;
    FARO_EXPECT(Scene.LoadMesh(Dir / "cuadrado.gltf", Error));
    FARO_EXPECT(Scene.Initialize(Device, Shaders));
    FARO_EXPECT(Scene.IsValid());
    FARO_EXPECT(Scene.GetMesh().GetTextureCount() == 1);
    if (Scene.GetMesh().GetTextureCount() == 1)
    {
        FARO_EXPECT(Scene.GetMesh().GetTexture(0)->GetMipCount() == 3); // 4×1 → 2×1 → 1×1
    }
    // De frente: cámara delante del modelo (+X del motor), sin elevación.
    Scene.GetOrbit().Yaw = 180.0f;
    Scene.GetOrbit().Pitch = 0.0f;
    // Iluminación plana (04C): sin sol ni luces locales y ambiente blanco de intensidad 1. Así el
    // color que sale es el de la textura y la prueba sigue comprobando UV, ejes y orden de vértices.
    Scene.GetLighting().Sun.Intensity = 0.0f;
    Scene.GetLighting().LocalLights.clear();
    Scene.GetLighting().Sky.Zenith = Scene.GetLighting().Sky.Horizon = Scene.GetLighting().Sky.Ground = {1, 1, 1, 1};
    Scene.GetLighting().Sky.AmbientIntensity = 1.0f;

    FRenderTarget Target;
    FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
    FSceneStyle Style;
    Style.Background = {0.0f, 0.0f, 1.0f, 1.0f};
    Style.bSkyAndFog = false;
    ID3D11DeviceContext* Context = Device.GetContext();
    Target.Bind(Context);
    Target.Clear(Context, Style.Background);
    Scene.Render(Context, Target, Style);
    TArray<FColor> Pixels;
    FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels));
    if (Pixels.size() != Size * Size)
    {
        return;
    }
    // El cuadrado ocupa el centro (encuadre automático). Mitad izquierda roja, derecha verde: así
    // se comprueban a la vez la textura, las UV, la conversión de ejes (sin espejo) y el orden de
    // los vértices (si estuviera al revés, la cara se descartaría y solo se vería el fondo azul).
    const FColor Left = At(Pixels, 23, 32);
    const FColor Right = At(Pixels, 41, 32);
    FARO_EXPECT(Left.R > 200 && Left.G < 40 && Left.B < 40);
    FARO_EXPECT(Right.G > 200 && Right.R < 40 && Right.B < 40);
    const FColor Corner = At(Pixels, 1, 1);
    FARO_EXPECT(Corner.B == 255 && Corner.R == 0 && Corner.G == 0);

    // Una instancia de material cambia el color sin tocar el archivo: el factor multiplica la textura.
    FMaterialInstance* Material = Scene.GetMesh().GetMaterial(0);
    FARO_EXPECT(Material != nullptr);
    if (Material != nullptr)
    {
        FARO_EXPECT(Material->SetVector("BaseColor", {0.5f, 0.5f, 0.5f, 1.0f}));
        Target.Clear(Context, Style.Background);
        Scene.Render(Context, Target, Style);
        FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels));
        const FColor Dimmed = At(Pixels, 23, 32);
        FARO_EXPECT(Dimmed.R > 110 && Dimmed.R < 150);
    }

    // Ortográfica: el cuadrado sigue en el centro y del mismo tamaño aproximado (el alto visible
    // equivale al de la perspectiva a la distancia del objetivo). El color base sigue a 0,5.
    Scene.SetProjection(ECameraProjection::Orthographic);
    Target.Clear(Context, Style.Background);
    Scene.Render(Context, Target, Style);
    FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels));
    FARO_EXPECT(At(Pixels, 41, 32).G > 110 && At(Pixels, 41, 32).R < 40);
    FARO_EXPECT(At(Pixels, 23, 32).R > 110 && At(Pixels, 23, 32).G < 40);
    FARO_EXPECT(At(Pixels, 1, 1).B == 255);
}

FARO_TEST(Renderer, MuestraSeDibujaYAltoContraste)
{
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    FMeshScene Scene;
    FString Error;
    FARO_EXPECT(Scene.LoadMesh(FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf", Error));
    FARO_EXPECT(Scene.Initialize(Device, Shaders));
    FARO_EXPECT(Scene.GetMesh().GetWarnings().empty());
    FRenderTarget Target;
    FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
    ID3D11DeviceContext* Context = Device.GetContext();

    FSceneStyle Style;
    Style.Background = {0.1f, 0.2f, 0.3f, 1.0f};
    Style.bSkyAndFog = false; // sin cielo ni suelo: el fondo es el color de borrado (04C)
    Target.Bind(Context);
    Target.Clear(Context, Style.Background);
    Scene.Render(Context, Target, Style);
    TArray<FColor> Pixels;
    FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels));
    if (Pixels.size() != Size * Size)
    {
        return;
    }
    const FColor Sky(26, 51, 77);
    const auto IsSky = [&](const FColor& C) { return std::abs(C.R - Sky.R) <= 1 && std::abs(C.G - Sky.G) <= 1 && std::abs(C.B - Sky.B) <= 1; };
    FARO_EXPECT(!IsSky(At(Pixels, 32, 32))); // el faro está en el centro
    FARO_EXPECT(IsSky(At(Pixels, 1, 1)));    // y no llena la imagen

    // Alto contraste: solo primer plano (blanco) y fondo (negro), y aun así se ve el faro.
    Style.Background = {0, 0, 0, 1};
    Style.Foreground = {1, 1, 1, 1};
    Style.bHighContrast = true;
    Target.Clear(Context, Style.Background);
    Scene.Render(Context, Target, Style);
    FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels));
    uint32 Foreground = 0;
    bool bOnlySystemColors = true;
    for (const FColor& Pixel : Pixels)
    {
        const bool bWhite = Pixel.R == 255 && Pixel.G == 255 && Pixel.B == 255;
        const bool bBlack = Pixel.R == 0 && Pixel.G == 0 && Pixel.B == 0;
        bOnlySystemColors = bOnlySystemColors && (bWhite || bBlack);
        Foreground += bWhite ? 1u : 0u;
    }
    FARO_EXPECT(bOnlySystemColors);
    FARO_EXPECT(Foreground > 20);

    // Contorno: aunque toda la malla sea oscura (mismo color que el fondo en alto contraste), la
    // silueta se cierra con un trazo de primer plano FUERA del objeto. Se busca el borde izquierdo
    // del faro en la fila central con la imagen normal y se mira 2 px más a la izquierda.
    uint32 FirstObjectX = Size;
    {
        FSceneStyle Normal;
        Normal.Background = {0.1f, 0.2f, 0.3f, 1.0f};
        Normal.bSkyAndFog = false;
        TArray<FColor> Plain;
        Target.Clear(Context, Normal.Background);
        Scene.Render(Context, Target, Normal);
        FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Plain));
        for (uint32 X = 0; X < Size && Plain.size() == Size * Size; ++X)
        {
            if (!IsSky(At(Plain, X, 40)))
            {
                FirstObjectX = X;
                break;
            }
        }
    }
    for (uint32 Index = 0; Index < Scene.GetMesh().GetMaterialCount(); ++Index)
    {
        Scene.GetMesh().GetMaterial(Index)->SetVector("BaseColor", {0, 0, 0, 1});
        Scene.GetMesh().GetMaterial(Index)->SetVector("Emissive", {0, 0, 0, 1});
    }
    Target.Clear(Context, Style.Background);
    Scene.Render(Context, Target, Style);
    FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels));
    FARO_EXPECT(FirstObjectX > 2 && FirstObjectX < Size);
    if (FirstObjectX > 2 && FirstObjectX < Size)
    {
        const FColor Outside = At(Pixels, FirstObjectX - 2, 40);
        FARO_EXPECT(Outside.R == 255 && Outside.G == 255 && Outside.B == 255);
    }
}

FARO_TEST(Renderer, MallaRecuperaTrasPerderDispositivoYSinFugas)
{
    FRenderDevice Device;
    FARO_EXPECT(InitWarp(Device));
    {
        FShaderLibrary Shaders;
        FARO_EXPECT(Shaders.Initialize(Device));
        FMeshScene Scene;
        FString Error;
        FARO_EXPECT(Scene.LoadMesh(FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf", Error));
        // Una segunda malla, añadida antes de tener dispositivo: también se resube (08B).
        FMeshData Other;
        FARO_EXPECT(ImportObjFromText("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", {}, Other, Error));
        const FStaticMesh* const Extra = Scene.AddMesh("otra", std::move(Other), Error);
        FARO_EXPECT(Extra != nullptr && Scene.FindMesh("otra") == Extra);
        Scene.SetInstances({FMatrix44::Identity, FMatrix44::Identity}, {nullptr, Extra});
        // Lo mismo que hace FSceneViewport: soltar en Lost, recrear en Restored (sin releer el disco).
        const FDelegateHandle Lost = Device.OnDeviceLost.Add([&] { Scene.Release(); });
        const FDelegateHandle Restored = Device.OnDeviceRestored.Add([&] { Scene.Initialize(Device, Shaders); });
        FARO_EXPECT(Scene.Initialize(Device, Shaders));
        FARO_EXPECT(Device.SimulateDeviceLost());
        FARO_EXPECT(Scene.IsValid());
        FARO_EXPECT(&Scene.GetInstanceMesh(0) == &Scene.GetMesh() && &Scene.GetInstanceMesh(1) == Extra);
        FRenderTarget Target;
        FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
        Target.Bind(Device.GetContext());
        Target.Clear(Device.GetContext(), FLinearColor{0, 0, 0, 1});
        Scene.Render(Device.GetContext(), Target, FSceneStyle{});
        TArray<FColor> Pixels;
        FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Device.GetContext(), Pixels));
        if (Pixels.size() == Size * Size)
        {
            FARO_EXPECT(At(Pixels, 32, 32).R > 0 || At(Pixels, 32, 32).G > 0);
        }
        Scene.RemoveMesh("otra");
        FARO_EXPECT(Scene.FindMesh("otra") == nullptr && &Scene.GetInstanceMesh(1) == &Scene.GetMesh());
        Device.OnDeviceLost.Remove(Lost);
        Device.OnDeviceRestored.Remove(Restored);
    }
    FARO_EXPECT(Device.ReportLiveObjects(true) <= 0);
}

