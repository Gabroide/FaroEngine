// AssetTests.cpp — pruebas de la etapa 08A: GUID, formato .fasset y su JSON, registro, dependencias,
// importación y reimportación de cada tipo admitido y vigilancia de los archivos de origen.
//
// Cada prueba usa su propia carpeta temporal y su propio sistema de archivos virtual, con /Game
// montado en ella: no toca Content ni depende de otras pruebas.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "Assets/AssetCooker.h"
#include "Assets/AssetImporter.h"
#include "Assets/AssetMesh.h"
#include "Assets/AssetPayloads.h"
#include "SoundReader.h"
#include "Paths.h"
#include "TestFramework.h"

using namespace Faro;

namespace
{
    constexpr const char* JpgBase64 =
        "/9j/4AAQSkZJRgABAQEAYABgAAD/2wBDAAMCAgMCAgMDAwMEAwMEBQgFBQQEBQoHBwYIDAoMDAsKCwsNDhIQDQ4RDgsLEBYQERMUFRUVDA8XGBYUGBIUFRT/"
        "2wBDAQMEBAUEBQkFBQkUDQsNFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBT/wAARCAAIABADASIAAhEBAxEB/"
        "8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAwQFBgcICQoL/8QAtRAAAgEDAwIEAwUFBAQAAAF9AQIDAAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkKFhcY"
        "GRolJicoKSo0NTY3ODk6Q0RFRkdISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmqKjpKWmp6ipqrKztLW2t7i5usLDxMXGx8jJytLT1NXW"
        "19jZ2uHi4+Tl5ufo6erx8vP09fb3+Pn6/8QAHwEAAwEBAQEBAQEBAQAAAAAAAAECAwQFBgcICQoL/"
        "8QAtREAAgECBAQDBAcFBAQAAQJ3AAECAxEEBSExBhJBUQdhcRMiMoEIFEKRobHBCSMzUvAVYnLRChYkNOEl8RcYGRomJygpKjU2Nzg5OkNERUZHSElKU1RVVldYWVpj"
        "ZGVmZ2hpanN0dXZ3eHl6goOEhYaHiImKkpOUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPExcbHyMnK0tPU1dbX2Nna4uPk5ebn6Onq8vP09fb3+Pn6/"
        "9oADAMBAAIRAxEAPwDxSiiivzc/tU//2Q==";
    constexpr const char* PngBase64 =
        "iVBORw0KGgoAAAANSUhEUgAAABAAAAAICAYAAADwdn+XAAAAAXNSR0IArs4c6QAAAARnQU1BAACxjwv8YQUAAAAJcEhZcwAADsMAAA7DAcdvqGQAAAAZSURBVChT"
        "YzihofGfEsyALkAqHjVgMBgAAJapC5D5ChBxAAAAAElFTkSuQmCC";

    [[nodiscard]] std::string FromBase64(std::string_view Text)
    {
        static constexpr std::string_view Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string Out;
        uint32 Bits = 0;
        int32 Count = 0;
        for (const char Character : Text)
        {
            const size_t Value = Alphabet.find(Character);
            if (Value == std::string_view::npos)
            {
                break;
            }
            Bits = (Bits << 6) | static_cast<uint32>(Value);
            Count += 6;
            if (Count >= 8)
            {
                Count -= 8;
                Out += static_cast<char>((Bits >> Count) & 255);
            }
        }
        return Out;
    }

    template <typename T>
    void Append(std::string& Out, T Value)
    {
        Out.append(reinterpret_cast<const char*>(&Value), sizeof(T));
    }

    void WriteFile(const std::filesystem::path& Path, std::string_view Content)
    {
        std::filesystem::create_directories(Path.parent_path());
        std::ofstream File(Path, std::ios::binary | std::ios::trunc);
        File.write(Content.data(), static_cast<std::streamsize>(Content.size()));
    }

    [[nodiscard]] std::string ReadFile(const std::filesystem::path& Path)
    {
        std::ifstream File(Path, std::ios::binary);
        return {std::istreambuf_iterator<char>(File), std::istreambuf_iterator<char>()};
    }

    [[nodiscard]] std::span<const uint8> AsBytes(std::string_view Text)
    {
        return {reinterpret_cast<const uint8*>(Text.data()), Text.size()};
    }

    // TGA de 32 bits sin comprimir, de un solo color.
    [[nodiscard]] std::string MakeTga(uint16 Width, uint16 Height, uint8 Red)
    {
        std::string Tga("\0\0\2\0\0\0\0\0\0\0\0\0", 12);
        Append(Tga, Width);
        Append(Tga, Height);
        Append(Tga, uint8{32});
        Append(Tga, uint8{8});
        for (int32 Pixel = 0; Pixel < Width * Height; ++Pixel)
        {
            Tga += {'\0', '\0', static_cast<char>(Red), '\xff'};
        }
        return Tga;
    }

    // DDS RGBA de 8 bits, un nivel.
    [[nodiscard]] std::string MakeDds(uint32 Width, uint32 Height, uint32 Pixel)
    {
        std::string Dds = "DDS ";
        for (const uint32 Value : {124u, 0x100Fu, Height, Width, Width * 4, 0u, 1u})
        {
            Append(Dds, Value);
        }
        Dds.append(44, '\0');
        for (const uint32 Value : {32u, 0x41u, 0u, 32u, 0xFFu, 0xFF00u, 0xFF0000u, 0xFF000000u, 0x1000u, 0u, 0u, 0u, 0u})
        {
            Append(Dds, Value);
        }
        for (uint32 Index = 0; Index < Width * Height; ++Index)
        {
            Append(Dds, Pixel);
        }
        return Dds;
    }

    // Bytes = muestras ya codificadas.
    [[nodiscard]] std::string MakeWav(uint16 Format, uint16 Bits, uint16 Channels, const std::string& Bytes)
    {
        std::string Wav = "RIFF";
        Append(Wav, static_cast<uint32>(36 + Bytes.size()));
        Wav += "WAVEfmt ";
        Append(Wav, uint32{16});
        Append(Wav, Format);
        Append(Wav, Channels);
        Append(Wav, uint32{8000});
        Append(Wav, uint32{8000u * Channels * Bits / 8});
        Append(Wav, static_cast<uint16>(Channels * Bits / 8));
        Append(Wav, Bits);
        Wav += "data";
        Append(Wav, static_cast<uint32>(Bytes.size()));
        return Wav + Bytes;
    }

    [[nodiscard]] std::string MakeWav16(std::initializer_list<int16> Samples, uint16 Channels = 1)
    {
        std::string Bytes;
        for (const int16 Sample : Samples)
        {
            Append(Bytes, Sample);
        }
        return MakeWav(1, 16, Channels, Bytes);
    }

    // Vorbis escribe los campos por bits, empezando por el menos significativo de cada byte.
    struct FBitWriter
    {
        std::string Bytes;
        uint32 Used = 0;

        void Write(uint64 Value, uint32 Count)
        {
            for (uint32 Bit = 0; Bit < Count; ++Bit, ++Used)
            {
                if (Used % 8 == 0)
                {
                    Bytes += '\0';
                }
                Bytes.back() = static_cast<char>(static_cast<uint8>(Bytes.back()) | (((Value >> Bit) & 1) << (Used % 8)));
            }
        }
        void WriteHeader(uint8 Type)
        {
            Write(Type, 8);
            for (const char Character : std::string_view("vorbis"))
            {
                Write(static_cast<uint8>(Character), 8);
            }
        }
    };

    [[nodiscard]] std::string MakeOggPage(uint8 Flags, uint64 Granule, uint32 Sequence, const std::vector<std::string>& Packets)
    {
        std::string Page = "OggS";
        Append(Page, uint8{0});
        Append(Page, Flags);
        Append(Page, Granule);
        Append(Page, uint32{0x4641524F}); // número de serie del flujo
        Append(Page, Sequence);
        Append(Page, uint32{0}); // CRC, abajo
        std::string Lacing;
        std::string Body;
        for (const std::string& Packet : Packets)
        {
            Lacing.append(Packet.size() / 255, '\xff');
            Lacing += static_cast<char>(Packet.size() % 255);
            Body += Packet;
        }
        Page += static_cast<char>(Lacing.size());
        Page += Lacing + Body;
        uint32 Crc = 0;
        for (const char Character : Page)
        {
            Crc ^= static_cast<uint32>(static_cast<uint8>(Character)) << 24;
            for (int32 Bit = 0; Bit < 8; ++Bit)
            {
                Crc = (Crc & 0x80000000u) != 0 ? (Crc << 1) ^ 0x04C11DB7u : Crc << 1;
            }
        }
        std::memcpy(Page.data() + 22, &Crc, sizeof(Crc));
        return Page;
    }

    // El OGG Vorbis más pequeño que suena: mono, 8 kHz, bloques de 256 muestras, un suelo plano y un
    // residuo con dos clases (vacía, o ±1 en cada coeficiente). Así no hace falta un archivo externo.
    [[nodiscard]] std::string MakeOgg(uint32 PacketCount)
    {
        FBitWriter Id;
        Id.WriteHeader(1);
        Id.Write(0, 32); // versión
        Id.Write(1, 8);  // canales
        Id.Write(8000, 32);
        Id.Write(0, 32);
        Id.Write(0, 32);
        Id.Write(0, 32);
        Id.Write(8, 4); // 2^8 muestras por bloque, corto y largo
        Id.Write(8, 4);
        Id.Write(1, 8);

        FBitWriter Comment;
        Comment.WriteHeader(3);
        Comment.Write(0, 32);
        Comment.Write(0, 32);
        Comment.Write(1, 8);

        FBitWriter Setup;
        Setup.WriteHeader(5);
        Setup.Write(1, 8); // dos diccionarios: 0 = clase de la partición, 1 = valor
        for (int32 Book = 0; Book < 2; ++Book)
        {
            Setup.Write(0x564342, 24);
            Setup.Write(1, 16); // dimensiones
            Setup.Write(2, 24); // entradas, de 1 bit cada una
            Setup.Write(0, 2);
            Setup.Write(0, 5);
            Setup.Write(0, 5);
            Setup.Write(static_cast<uint32>(Book), 4);
            if (Book == 1)
            {
                Setup.Write((788ull << 21) | (1ull << 31) | 1, 32); // mínimo -1 (coma flotante de Vorbis)
                Setup.Write((788ull << 21) | 2, 32);                // incremento 2
                Setup.Write(0, 4);
                Setup.Write(0, 1);
                Setup.Write(0b10, 2);
            }
        }
        Setup.Write(0, 6 + 16); // transformación de tiempo: sin uso
        Setup.Write(0, 6);
        Setup.Write(1, 16); // suelo de tipo 1 sin particiones: una recta entre los dos extremos
        Setup.Write(0, 5);
        Setup.Write(0, 2);
        Setup.Write(7, 4);
        Setup.Write(0, 6);
        Setup.Write(1, 16); // residuo de tipo 1: 16 particiones de 8 coeficientes
        Setup.Write(0, 24);
        Setup.Write(128, 24);
        Setup.Write(7, 24);
        Setup.Write(1, 6);
        Setup.Write(0, 8);
        Setup.Write(0, 4); // clase 0: sin datos
        Setup.Write(1, 4); // clase 1: una pasada
        Setup.Write(1, 8); // con el diccionario 1
        Setup.Write(0, 6 + 16 + 1 + 1 + 2 + 8 + 8 + 8); // una correspondencia, todo a cero
        Setup.Write(0, 6 + 1 + 16 + 16 + 8);            // un modo, bloque corto
        Setup.Write(1, 1);

        std::vector<std::string> Packets;
        for (uint32 Index = 0; Index < PacketCount; ++Index)
        {
            FBitWriter Packet;
            Packet.Write(0, 1); // audio
            Packet.Write(1, 1); // con suelo
            Packet.Write(200, 8);
            Packet.Write(200, 8);
            for (int32 Partition = 0; Partition < 16; ++Partition)
            {
                Packet.Write(Partition == 1 ? 1u : 0u, 1);
                if (Partition == 1)
                {
                    Packet.Write(0b01100101, 8);
                }
            }
            Packets.push_back(Packet.Bytes);
        }
        return MakeOggPage(2, 0, 0, {Id.Bytes}) + MakeOggPage(0, 0, 1, {Comment.Bytes, Setup.Bytes}) +
               MakeOggPage(4, (PacketCount - 1) * 128ull, 2, Packets);
    }

    [[nodiscard]] std::string MakeObj(float Size, std::string_view Materials)
    {
        std::string Obj = FString::Printf("mtllib casa.mtl\nv 0 0 0\nv {} 0 0\nv 0 {} 0\nvt 0 0\nvt 1 0\nvt 0 1\n", Size, Size).ToStdString();
        for (const FString& Material : FString(Materials).Split(";", true))
        {
            Obj += "usemtl " + Material.ToStdString() + "\nf 1/1 2/2 3/3\n";
        }
        return Obj;
    }

    // Carpeta temporal con /Game y otra fuera de los montajes para los orígenes.
    struct FFixture
    {
        std::filesystem::path Root;
        std::filesystem::path Sources;
        FVirtualFileSystem Files;
        FAssetRegistry Registry{Files};
        FAssetImporter Importer{Registry};
        FAssetImportResult Result;

        explicit FFixture(const wchar_t* Name)
            : Root(std::filesystem::temp_directory_path() / (L"FaroAssets_" + std::to_wstring(GetCurrentProcessId()) + L"_" + Name))
        {
            std::filesystem::remove_all(Root);
            Sources = Root / L"Origen";
            std::filesystem::create_directories(Sources);
            std::filesystem::create_directories(Root / L"Contenido");
            Files.Mount("/Game", Root / L"Contenido");
        }
        ~FFixture()
        {
            std::error_code Error;
            std::filesystem::remove_all(Root, Error);
        }

        bool Import(const wchar_t* Source, const FAssetImportSettings& Settings = {})
        {
            const bool bOk = Importer.Import(Sources / Source, "/Game", Settings, Result);
            if (!bOk)
            {
                Tests::ReportFailure(__FILE__, __LINE__, Result.Error.ToStdString());
            }
            return bOk;
        }
        [[nodiscard]] FAsset Load(const FGuid& Id) const
        {
            FAsset Asset;
            FString Error;
            if (!Registry.Load(Id, Asset, Error))
            {
                Tests::ReportFailure(__FILE__, __LINE__, Error.ToStdString());
            }
            return Asset;
        }
        [[nodiscard]] FGuid IdOf(std::string_view Path) const
        {
            const FAssetInfo* const Info = Registry.FindByPath(Path);
            return Info != nullptr ? Info->Header.Id : FGuid{};
        }
    };

    [[nodiscard]] FAsset MakeSampleAsset()
    {
        FAsset Asset;
        Asset.Header.Id = FGuid::NewGuid();
        Asset.Header.Type = EAssetType::Material;
        Asset.Header.Sources = {{"/Game/Origen/Árbol.gltf", 0xFEDCBA9876543210ull}, {"C:/x/y.bin", 1}};
        Asset.Header.SubObject = "material:Corteza «vieja»";
        Asset.Header.Settings = {.UnitScale = 0.1f, .bRecomputeNormals = true, .bImportMaterials = false, .bGenerateMipmaps = false, .bForceMono = true};
        Asset.Header.Dependencies = {{FGuid::NewGuid(), "/Game/Corteza"}};
        for (int32 Index = 0; Index < 1000; ++Index)
        {
            Asset.Payload.push_back(static_cast<uint8>(Index * 7));
        }
        return Asset;
    }

    // Importa Source, lo cambia por Changed y lo reimporta: mismo GUID, misma ruta y datos nuevos.
    void CheckReimport(const wchar_t* Source, EAssetType Type, const std::string& Original, const std::string& Changed, bool bNewPayload = true)
    {
        FFixture Fixture(Source);
        WriteFile(Fixture.Sources / Source, Original);
        if (!Fixture.Import(Source))
        {
            return;
        }
        const FGuid Id = Fixture.Result.MainAsset;
        const FAsset Before = Fixture.Load(Id);
        FARO_EXPECT(Before.Header.Type == Type);
        FARO_EXPECT(Before.Header.Dependencies.empty());
        FARO_EXPECT(FAssetSourceMonitor::FindModified(Fixture.Registry).empty());

        WriteFile(Fixture.Sources / Source, Changed);
        const std::vector<FGuid> Modified = FAssetSourceMonitor::FindModified(Fixture.Registry);
        FARO_EXPECT(Modified.size() == 1 && Modified[0] == Id);
        FARO_EXPECT(Fixture.Importer.Reimport(Id, Fixture.Result));
        FARO_EXPECT(Fixture.Result.MainAsset == Id && Fixture.Result.Assets.size() == 1 && !Fixture.Result.Assets[0].bCreated);
        const FAsset After = Fixture.Load(Id);
        FARO_EXPECT(!bNewPayload || After.Payload != Before.Payload);
        FARO_EXPECT(Fixture.Registry.Num() == 1);
        FARO_EXPECT(FAssetSourceMonitor::FindModified(Fixture.Registry).empty());

        // Un origen dañado no estropea lo que había.
        WriteFile(Fixture.Sources / Source, "esto no es nada");
        FARO_EXPECT(!Fixture.Importer.Reimport(Id, Fixture.Result));
        FARO_EXPECT(!Fixture.Result.Error.IsEmpty());
        FARO_EXPECT(Fixture.Load(Id) == After);
    }
}

FARO_TEST(Asset, GuidIdaYVuelta)
{
    const FGuid Id = FGuid::NewGuid();
    FGuid Parsed;
    FARO_EXPECT(Id.IsValid() && Id != FGuid::NewGuid());
    FARO_EXPECT(FGuid::Parse(Id.ToString().View(), Parsed) && Parsed == Id);
    FARO_EXPECT(FGuid::Parse(Id.ToString().ToUpper().View(), Parsed) && Parsed == Id);
    FARO_EXPECT(!FGuid::Parse("", Parsed));
    FARO_EXPECT(!FGuid::Parse("0123456789abcdef0123456789abcdef0123", Parsed));
    FARO_EXPECT(!FGuid::Parse("0123456g-89ab-4def-8123-456789abcdef", Parsed));
}

FARO_TEST(Asset, BinarioYTextoSonEquivalentes)
{
    FAsset Asset = MakeSampleAsset();
    for (const size_t PayloadSize : {1000u, 999u, 998u, 0u}) // los tres rellenos posibles de base64, y vacío
    {
        Asset.Payload.resize(PayloadSize);
        FAsset FromBinary;
        FAsset FromText;
        FString Error;
        FARO_EXPECT(ReadAssetBinary(WriteAssetBinary(Asset), FromBinary, Error) && FromBinary == Asset);
        FARO_EXPECT(ReadAssetText(WriteAssetText(FromBinary).View(), FromText, Error) && FromText == Asset);
        // git puede convertir los finales de línea.
        const FString Crlf = WriteAssetText(Asset).Replace("\n", "\r\n");
        FARO_EXPECT(ReadAssetText(Crlf.View(), FromText, Error) && FromText == Asset);
        FARO_EXPECT(HashAssetText(Crlf.View()) == HashAssetText(WriteAssetText(Asset).View()));
    }
}

FARO_TEST(Asset, ArchivosDanadosSeRechazan)
{
    const FAsset Asset = MakeSampleAsset();
    const std::vector<uint8> Good = WriteAssetBinary(Asset);
    FAsset Out;
    FString Error;
    bool bAllRejected = true;
    for (size_t Size = 0; Size < Good.size(); ++Size)
    {
        bAllRejected &= !ReadAssetBinary(std::span(Good).first(Size), Out, Error);
    }
    FARO_EXPECT(bAllRejected);
    // Un byte cambiado en cualquier punto no debe colgar el lector; en los datos, además, se detecta.
    for (size_t Index = 0; Index < Good.size(); ++Index)
    {
        std::vector<uint8> Bad = Good;
        Bad[Index] ^= 0xFF;
        const bool bRead = ReadAssetBinary(Bad, Out, Error);
        bAllRejected &= Index < Good.size() - Asset.Payload.size() || !bRead;
    }
    FARO_EXPECT(bAllRejected);

    const FString Text = WriteAssetText(Asset);
    FARO_EXPECT(!ReadAssetText(Text.Replace("\"PayloadHash\": \"", "\"PayloadHash\": \"0").View(), Out, Error));
    FARO_EXPECT(!ReadAssetText(Text.Replace("\"Material\"", "\"Otro\"").View(), Out, Error));
    FARO_EXPECT(!ReadAssetText(("<<<<<<< HEAD\n" + Text.ToStdString()), Out, Error) && !Error.IsEmpty());
}

FARO_TEST(Asset, ElTextoMandaYLoQueFaltaSeRegenera)
{
    FFixture Fixture(L"Sincronizar");
    const std::filesystem::path Base = Fixture.Root / L"Contenido" / L"Casa.v2";
    const std::filesystem::path Binary = Fixture.Root / L"Contenido" / L"Casa.v2.fasset";
    const std::filesystem::path Text = Fixture.Root / L"Contenido" / L"Casa.v2.fasset.json";
    FAsset Asset = MakeSampleAsset();
    FAsset Loaded;
    FAssetHeader Header;
    FString Error;
    FARO_EXPECT(SaveAsset(Base, Asset, Error));

    std::filesystem::remove(Binary); // recién clonado
    FARO_EXPECT(LoadAssetHeader(Base, Header, Error) && Header == Asset.Header && std::filesystem::exists(Binary));
    std::filesystem::remove(Text);
    FARO_EXPECT(LoadAsset(Base, Loaded, Error) && Loaded == Asset && std::filesystem::exists(Text));

    // Tras un "git pull": texto nuevo y más reciente que el binario.
    Asset.Payload.assign(50, uint8{9});
    WriteFile(Text, WriteAssetText(Asset).View());
    std::filesystem::last_write_time(Text, std::filesystem::last_write_time(Binary) + std::chrono::seconds(5));
    FARO_EXPECT(LoadAsset(Base, Loaded, Error) && Loaded == Asset);

    // Datos del binario dañados con la cabecera intacta: se recupera del texto.
    std::string Bytes = ReadFile(Binary);
    Bytes.back() = static_cast<char>(~Bytes.back());
    WriteFile(Binary, Bytes);
    std::filesystem::last_write_time(Binary, std::filesystem::last_write_time(Text) + std::chrono::seconds(5));
    FARO_EXPECT(LoadAsset(Base, Loaded, Error) && Loaded == Asset);
}

FARO_TEST(Asset, SistemaDeArchivosRutasInversas)
{
    FFixture Fixture(L"Rutas");
    Fixture.Files.Mount("/Engine", Fixture.Root);
    const auto Inside = Fixture.Files.MakeVirtual(Fixture.Root / L"Contenido" / L"Ñu" / L"a.png");
    FARO_EXPECT(Inside.has_value() && Inside->View() == "/Game/Ñu/a.png"); // gana el montaje más profundo
    const auto Outer = Fixture.Files.MakeVirtual(Fixture.Root / L"Contenido2" / L"a.png");
    FARO_EXPECT(Outer.has_value() && Outer->View() == "/Engine/Contenido2/a.png");
    FARO_EXPECT(!Fixture.Files.MakeVirtual(Fixture.Root.parent_path() / L"a.png").has_value());
}

FARO_TEST(Asset, RegistroDependenciasYProblemas)
{
    FFixture Fixture(L"Registro");
    // /Game dentro de /Engine, como en el editor: nada debe aparecer dos veces.
    Fixture.Files.Mount("/Engine", Fixture.Root);
    FAsset Mesh = MakeSampleAsset();
    FAsset Material = MakeSampleAsset();
    FAsset Texture = MakeSampleAsset();
    Mesh.Header.Type = EAssetType::StaticMesh;
    Texture.Header.Type = EAssetType::Texture;
    Mesh.Header.Dependencies = {{Material.Header.Id, "/Game/B"}};
    Material.Header.Dependencies = {{Texture.Header.Id, "/Game/C"}};
    Texture.Header.Dependencies = {{Mesh.Header.Id, "/Game/A"}}; // ciclo: no debe colgar la búsqueda
    FString Error;
    FARO_EXPECT(Fixture.Registry.Save("/Game/A", Mesh, Error));
    FARO_EXPECT(Fixture.Registry.Save("/Game/B", Material, Error));
    FARO_EXPECT(Fixture.Registry.Save("/Game/C", Texture, Error));
    FARO_EXPECT(!Fixture.Registry.Save("/Game/a", Texture, Error)); // ocupada por otro asset

    FARO_EXPECT(Fixture.Registry.Scan().empty() && Fixture.Registry.Num() == 3);
    FARO_EXPECT(Fixture.IdOf("/game/a") == Mesh.Header.Id);
    FARO_EXPECT(Fixture.Registry.GetAssets(EAssetType::Texture).size() == 1);
    FARO_EXPECT(Fixture.Registry.GetDependencies(Mesh.Header.Id) == std::vector{Material.Header.Id});
    FARO_EXPECT((Fixture.Registry.GetDependencies(Mesh.Header.Id, true) == std::vector{Material.Header.Id, Texture.Header.Id}));
    FARO_EXPECT(Fixture.Registry.GetReferencers(Texture.Header.Id) == std::vector{Material.Header.Id});
    FARO_EXPECT(Fixture.Registry.FindBrokenDependencies().empty());

    // Copia hecha con el Explorador (GUID repetido), archivo dañado y dependencia que falta.
    const std::filesystem::path Content = Fixture.Root / L"Contenido";
    std::filesystem::copy_file(Content / L"A.fasset", Content / L"A - copia.fasset");
    std::filesystem::copy_file(Content / L"A.fasset", Content / L"Z.fasset");
    WriteFile(Content / L"Roto.fasset", "FAST");
    std::filesystem::remove(Content / L"C.fasset");
    std::filesystem::remove(Content / L"C.fasset.json");
    const std::vector<FString> Problems = Fixture.Registry.Scan();
    FARO_EXPECT(Problems.size() == 3);
    FARO_EXPECT(Fixture.Registry.Num() == 2);
    const std::vector<FBrokenDependency> Broken = Fixture.Registry.FindBrokenDependencies();
    FARO_EXPECT(Broken.size() == 1 && Broken[0].Owner == Material.Header.Id && Broken[0].Missing.LastKnownPath.View() == "/Game/C");
}

FARO_TEST(Asset, ReimportarImagenes)
{
    CheckReimport(L"a.tga", EAssetType::Texture, MakeTga(4, 4, 10), MakeTga(8, 4, 200));
    CheckReimport(L"a.dds", EAssetType::Texture, MakeDds(4, 4, 0xFF0000FF), MakeDds(4, 4, 0xFF00FF00));
    // PNG y JPG: los bytes que siguen al final de la imagen se ignoran; cambia el archivo, no los píxeles.
    CheckReimport(L"a.png", EAssetType::Texture, FromBase64(PngBase64), FromBase64(PngBase64) + "x", false);
    CheckReimport(L"a.jpg", EAssetType::Texture, FromBase64(JpgBase64), FromBase64(JpgBase64) + "x", false);
}

FARO_TEST(Asset, ReimportarSonidos)
{
    CheckReimport(L"a.wav", EAssetType::Sound, MakeWav16({1, 2, 3}), MakeWav16({4, 5}));
    CheckReimport(L"a.ogg", EAssetType::Sound, MakeOgg(6), MakeOgg(9));
}

FARO_TEST(Asset, OpcionesDeTextura)
{
    FFixture Fixture(L"Opciones");
    for (const auto& [Name, Content] : {std::pair{L"a.png", FromBase64(PngBase64)}, std::pair{L"b.jpg", FromBase64(JpgBase64)}})
    {
        WriteFile(Fixture.Sources / Name, Content);
        Renderer::FTextureData Texture;
        FString Error;
        FARO_EXPECT(Fixture.Import(Name));
        const FGuid Id = Fixture.Result.MainAsset;
        FARO_EXPECT(ReadTexturePayload(Fixture.Load(Id).Payload, Texture, Error));
        FARO_EXPECT(Texture.GetWidth() == 16 && Texture.GetHeight() == 8 && Texture.Mips.size() == 5);
        FARO_EXPECT(Texture.Mips[0].Bytes[0] > 190 && Texture.Mips[0].Bytes[1] < 50); // rojo
        // Importar otra vez en la misma carpeta actualiza el mismo asset con las opciones nuevas.
        FARO_EXPECT(Fixture.Import(Name, {.bGenerateMipmaps = false}));
        FARO_EXPECT(Fixture.Result.MainAsset == Id && !Fixture.Result.Assets[0].bCreated);
        FARO_EXPECT(ReadTexturePayload(Fixture.Load(Id).Payload, Texture, Error) && Texture.Mips.size() == 1);
        // Y reimportar las respeta.
        FARO_EXPECT(Fixture.Importer.Reimport(Id, Fixture.Result));
        FARO_EXPECT(ReadTexturePayload(Fixture.Load(Id).Payload, Texture, Error) && Texture.Mips.size() == 1);
    }
}

FARO_TEST(Asset, FormatosDeSonido)
{
    Audio::FSoundData Sound;
    FString Error;
    FARO_EXPECT(Audio::ImportWav(AsBytes(MakeWav(1, 8, 1, std::string("\x80\x00\xff", 3))), Sound, Error));
    FARO_EXPECT((Sound.Samples == std::vector<int16>{0, -32768, 32512}));
    FARO_EXPECT(Audio::ImportWav(AsBytes(MakeWav(1, 24, 1, std::string("\x99\x34\x12\x00\x00\x80", 6))), Sound, Error));
    FARO_EXPECT((Sound.Samples == std::vector<int16>{0x1234, -32768}));
    std::string Floats;
    for (const float Value : {0.0f, 1.0f, -2.0f})
    {
        Append(Floats, Value);
    }
    FARO_EXPECT(Audio::ImportWav(AsBytes(MakeWav(3, 32, 1, Floats)), Sound, Error));
    FARO_EXPECT((Sound.Samples == std::vector<int16>{0, 32767, -32767}));
    FARO_EXPECT(Audio::ImportWav(AsBytes(MakeWav16({100, 300, -10, -30}, 2)), Sound, Error) && Sound.GetFrameCount() == 2);
    Sound.ConvertToMono();
    FARO_EXPECT((Sound.ChannelCount == 1 && Sound.Samples == std::vector<int16>{200, -20}));
    FARO_EXPECT(!Audio::ImportWav(AsBytes(MakeWav(2, 4, 1, "adpcm")), Sound, Error)); // ADPCM

    FARO_EXPECT(Audio::ImportOgg(AsBytes(MakeOgg(6)), Sound, Error));
    FARO_EXPECT(Sound.SampleRate == 8000 && Sound.ChannelCount == 1 && Sound.GetFrameCount() == 640);
    FARO_EXPECT(std::ranges::any_of(Sound.Samples, [](int16 Sample) { return Sample > 100; }));

    // Cortados en cualquier punto no cuelgan ni leen fuera.
    for (const std::string& File : {MakeWav16({1, 2, 3, 4}), MakeOgg(6)})
    {
        for (size_t Size = 0; Size < File.size(); ++Size)
        {
            const std::span<const uint8> Cut = AsBytes(File).first(Size);
            (void)Audio::ImportWav(Cut, Sound, Error);
            (void)Audio::ImportOgg(Cut, Sound, Error);
        }
    }
}

FARO_TEST(Asset, ObjConMaterialesTexturasYReimportacion)
{
    FFixture Fixture(L"Obj");
    const auto WriteMtl = [&](std::string_view Color)
    {
        WriteFile(Fixture.Sources / L"casa.mtl", "newmtl Pared\nKd " + std::string(Color) +
                                                     "\nmap_Kd ladrillo.tga\nnewmtl Tejado\nKd 1 1 1\nmap_Kd ladrillo.tga\nmap_Ke falta.png\n");
    };
    WriteMtl("1 0 0");
    WriteFile(Fixture.Sources / L"ladrillo.tga", MakeTga(4, 4, 10));
    WriteFile(Fixture.Sources / L"Casa.obj", MakeObj(1.0f, "Pared;Tejado"));
    if (!Fixture.Import(L"Casa.obj"))
    {
        return;
    }
    // Malla → 2 materiales → la misma textura. La que falta es un aviso, no un error.
    const FGuid Mesh = Fixture.Result.MainAsset;
    FARO_EXPECT(Fixture.Result.Assets.size() == 4 && Fixture.Result.Warnings.size() == 1);
    const FGuid Wall = Fixture.IdOf("/Game/Casa_Pared");
    const FGuid Roof = Fixture.IdOf("/Game/Casa_Tejado");
    const FGuid Brick = Fixture.IdOf("/Game/ladrillo");
    FARO_EXPECT(Wall.IsValid() && Roof.IsValid() && Brick.IsValid());
    FARO_EXPECT((Fixture.Registry.GetDependencies(Mesh) == std::vector{Wall, Roof}));
    FARO_EXPECT((Fixture.Registry.GetReferencers(Brick) == std::vector{Wall, Roof}));
    FARO_EXPECT(Fixture.Registry.GetDependencies(Mesh, true).size() == 3);
    FARO_EXPECT(Fixture.Registry.FindBrokenDependencies().empty());

    FStaticMeshAssetData MeshData;
    FMaterialAssetData MaterialData;
    FString Error;
    FARO_EXPECT(ReadMeshPayload(Fixture.Load(Mesh).Payload, MeshData, Error));
    FARO_EXPECT((MeshData.Materials == std::vector{Wall, Roof} && MeshData.Mesh.GetTriangleCount() == 2));
    FARO_EXPECT_NEAR(MeshData.Mesh.BoundsMax.Z, 100.0f);
    FARO_EXPECT(ReadMaterialPayload(Fixture.Load(Wall).Payload, MaterialData, Error));
    FARO_EXPECT(MaterialData.BaseColorTexture == Brick && !MaterialData.EmissiveTexture.IsValid());

    // Cambiar solo el .mtl también cuenta como cambio de la malla.
    WriteMtl("0 1 0");
    FARO_EXPECT(FAssetSourceMonitor::FindModified(Fixture.Registry) == std::vector{Mesh});
    // Reimportar desde una pieza reimporta la malla entera.
    FARO_EXPECT(Fixture.Importer.Reimport(Wall, Fixture.Result) && Fixture.Result.MainAsset == Mesh);
    FARO_EXPECT(ReadMaterialPayload(Fixture.Load(Wall).Payload, MaterialData, Error));
    FARO_EXPECT_NEAR(MaterialData.Desc.BaseColor.G, 1.0f);

    // La malla pierde un material: el asset se conserva, con aviso, y los demás GUID no cambian.
    WriteFile(Fixture.Sources / L"casa.mtl", "newmtl Pared\nmap_Kd ladrillo.tga\n");
    WriteFile(Fixture.Sources / L"Casa.obj", MakeObj(2.0f, "Pared"));
    FARO_EXPECT(Fixture.Importer.Reimport(Mesh, Fixture.Result) && Fixture.Result.Warnings.size() == 1);
    FARO_EXPECT(Fixture.Registry.GetDependencies(Mesh) == std::vector{Wall});
    FARO_EXPECT(Fixture.Registry.Find(Roof) != nullptr);
    FARO_EXPECT(!Fixture.Importer.Reimport(Roof, Fixture.Result) && !Fixture.Result.Error.IsEmpty());
    FARO_EXPECT(ReadMeshPayload(Fixture.Load(Mesh).Payload, MeshData, Error));
    FARO_EXPECT_NEAR(MeshData.Mesh.BoundsMax.Z, 200.0f);

    // La textura desaparece del disco: la malla sigue usando el asset que ya había.
    std::filesystem::remove(Fixture.Sources / L"ladrillo.tga");
    FARO_EXPECT(Fixture.Importer.Reimport(Mesh, Fixture.Result) && Fixture.Result.Warnings.size() == 1);
    FARO_EXPECT(Fixture.Registry.GetDependencies(Wall) == std::vector{Brick});

    // Todo lo anterior está también en disco.
    FARO_EXPECT(Fixture.Registry.Scan().empty() && Fixture.Registry.Num() == 4);

    std::filesystem::remove(Fixture.Sources / L"Casa.obj");
    FARO_EXPECT(!Fixture.Importer.Reimport(Mesh, Fixture.Result));
}

FARO_TEST(Asset, GltfDeMuestraYBinAparte)
{
    FFixture Fixture(L"Gltf");
    const std::filesystem::path Sample = FPaths::FindEngineContentDir() / L"Meshes";
    for (const wchar_t* const Name : {L"Muestra.gltf", L"Muestra.bin", L"Muestra_Torre.png"})
    {
        std::filesystem::copy_file(Sample / Name, Fixture.Sources / Name);
    }
    if (!Fixture.Import(L"Muestra.gltf"))
    {
        return;
    }
    const FGuid Mesh = Fixture.Result.MainAsset;
    FARO_EXPECT(Fixture.Result.Warnings.empty() && Fixture.Registry.FindBrokenDependencies().empty());
    FARO_EXPECT(Fixture.Registry.Find(Mesh)->Path.View() == "/Game/Muestra");
    FARO_EXPECT(Fixture.Registry.Find(Mesh)->Header.Sources.size() == 2); // .gltf y .bin
    const std::vector<FGuid> All = Fixture.Registry.GetDependencies(Mesh, true);
    FARO_EXPECT(std::ranges::find(All, Fixture.IdOf("/Game/Muestra_Torre")) != All.end());

    // Solo cambia el .bin: se detecta y los GUID se conservan.
    const std::string Bin = ReadFile(Fixture.Sources / L"Muestra.bin");
    WriteFile(Fixture.Sources / L"Muestra.bin", Bin + std::string(4, '\0'));
    FARO_EXPECT(FAssetSourceMonitor::FindModified(Fixture.Registry) == std::vector{Mesh});
    FARO_EXPECT(Fixture.Importer.Reimport(Mesh, Fixture.Result) && Fixture.Registry.GetDependencies(Mesh, true) == All);

    // Sin materiales y a escala 1.
    FARO_EXPECT(Fixture.Import(L"Muestra.gltf", {.UnitScale = 1.0f, .bRecomputeNormals = true, .bImportMaterials = false}));
    FARO_EXPECT(Fixture.Result.MainAsset == Mesh && Fixture.Registry.GetDependencies(Mesh).empty());
}

FARO_TEST(Asset, NombresYDestinos)
{
    FFixture Fixture(L"Nombres");
    WriteFile(Fixture.Sources / L"a.tga", MakeTga(2, 2, 1));
    WriteFile(Fixture.Sources / L"Otra" / L"a.tga", MakeTga(2, 2, 2));
    WriteFile(Fixture.Root / L"Contenido" / L"a_2.fasset", "dañado"); // no está en el registro, pero no se pisa
    FARO_EXPECT(Fixture.Import(L"a.tga"));
    FARO_EXPECT(Fixture.Import(L"Otra/a.tga"));
    FARO_EXPECT(Fixture.Registry.Find(Fixture.Result.MainAsset)->Path.View() == "/Game/a_3");
    FARO_EXPECT(ReadFile(Fixture.Root / L"Contenido" / L"a_2.fasset") == "dañado");
    // En otra carpeta es otro asset.
    FARO_EXPECT(Fixture.Importer.Import(Fixture.Sources / L"a.tga", "/Game/Sub/", {}, Fixture.Result));
    FARO_EXPECT(Fixture.Result.Assets[0].bCreated && Fixture.Result.Assets[0].Path.View() == "/Game/Sub/a");
    // Origen dentro de /Game: se guarda con su ruta virtual, válida en cualquier equipo.
    WriteFile(Fixture.Root / L"Contenido" / L"Origen" / L"b.tga", MakeTga(2, 2, 3));
    FARO_EXPECT(Fixture.Importer.Import(Fixture.Root / L"Contenido" / L"Origen" / L"b.tga", "/Game", {}, Fixture.Result));
    FARO_EXPECT(Fixture.Registry.Find(Fixture.Result.MainAsset)->Header.Sources[0].Path.View() == "/Game/Origen/b.tga");

    FARO_EXPECT(!Fixture.Importer.Import(Fixture.Sources / L"a.tga", "/Nada", {}, Fixture.Result));
    FARO_EXPECT(!Fixture.Importer.Import(Fixture.Sources / L"a.tga", "/Game/../..", {}, Fixture.Result));
    FARO_EXPECT(!Fixture.Importer.Import(Fixture.Sources / L"a.txt", "/Game", {}, Fixture.Result));
    FARO_EXPECT(!Fixture.Importer.Import(Fixture.Sources / L"no_existe.png", "/Game", {}, Fixture.Result));
}

FARO_TEST(Asset, VigilanciaDeOrigenes)
{
    FFixture Fixture(L"Vigilar");
    WriteFile(Fixture.Sources / L"a.tga", MakeTga(2, 2, 1));
    FARO_EXPECT(Fixture.Import(L"a.tga"));
    const FGuid Id = Fixture.Result.MainAsset;
    WriteFile(Fixture.Sources / L"a.tga", MakeTga(2, 2, 2)); // cambió con el editor cerrado
    FAssetSourceMonitor Monitor;
    FARO_EXPECT(Monitor.Poll(Fixture.Registry).empty()); // aún podría estar escribiéndose
    FARO_EXPECT(Monitor.Poll(Fixture.Registry) == std::vector{Id});
    FARO_EXPECT(Monitor.Poll(Fixture.Registry).empty()); // cada cambio se dice una vez
    FARO_EXPECT(Fixture.Importer.Reimport(Id, Fixture.Result));

    // Tocar la fecha sin cambiar el contenido no reimporta.
    const std::filesystem::path Path = Fixture.Sources / L"a.tga";
    std::filesystem::last_write_time(Path, std::filesystem::last_write_time(Path) + std::chrono::seconds(9));
    FARO_EXPECT(Monitor.Poll(Fixture.Registry).empty() && Monitor.Poll(Fixture.Registry).empty());

    WriteFile(Path, MakeTga(4, 4, 3));
    FARO_EXPECT(Monitor.Poll(Fixture.Registry).empty());
    WriteFile(Path, MakeTga(8, 8, 3)); // sigue cambiando
    FARO_EXPECT(Monitor.Poll(Fixture.Registry).empty());
    FARO_EXPECT(Monitor.Poll(Fixture.Registry) == std::vector{Id});

    std::filesystem::remove(Path);
    FARO_EXPECT(Monitor.Poll(Fixture.Registry).empty() && Monitor.Poll(Fixture.Registry).empty());
}

// --- 08B: cambios de sitio, borrado y cocinado ------------------------------------------------------
namespace
{
    // Una malla con material y textura, los tres en /Game/Casas.
    struct FHouseFixture : FFixture
    {
        FGuid Mesh;
        FGuid Material;
        FGuid Texture;

        explicit FHouseFixture(const wchar_t* Name) : FFixture(Name)
        {
            // El origen está dentro del montaje: su ruta guardada es virtual y debe seguir a la carpeta.
            const std::filesystem::path Folder = Root / L"Contenido" / L"Casas";
            WriteFile(Folder / L"casa.obj", MakeObj(1.0f, "Pared"));
            WriteFile(Folder / L"casa.mtl", "newmtl Pared\nKd 1 0 0\nmap_Kd pared.tga\n");
            WriteFile(Folder / L"pared.tga", MakeTga(4, 4, 200));
            if (!Importer.Import(Folder / L"casa.obj", "/Game/Casas", {}, Result))
            {
                Tests::ReportFailure(__FILE__, __LINE__, Result.Error.ToStdString());
            }
            for (const FImportedAsset& Asset : Result.Assets)
            {
                (Asset.Type == EAssetType::StaticMesh ? Mesh : Asset.Type == EAssetType::Material ? Material : Texture) = Asset.Id;
            }
        }
    };

    bool RemoveForTest(const std::vector<std::filesystem::path>& Paths)
    {
        std::error_code Error;
        for (const std::filesystem::path& Path : Paths)
        {
            std::filesystem::remove_all(Path, Error);
        }
        return !Error;
    }
}

FARO_TEST(Asset, NombresValidos)
{
    FString Error;
    for (const char* Good : {"Torre", "Casa vieja", "Árbol.v2", "com", "consola"})
    {
        FARO_EXPECT(ValidateAssetName(Good, Error));
    }
    for (const char* Bad : {"", " Torre", "Torre ", "Torre.", ".git", "a/b", "a\\b", "a:b", "a*", "con", "COM1", "nul.x", "a\nb"})
    {
        Error = FString();
        FARO_EXPECT(!ValidateAssetName(Bad, Error) && !Error.IsEmpty());
    }
}

FARO_TEST(Asset, RenombrarConservaReferencias)
{
    FHouseFixture Fixture(L"Renombrar");
    FString Error;
    const FString OldPath = Fixture.Registry.Find(Fixture.Material)->Path;
    FARO_EXPECT(Fixture.Registry.MoveAsset(Fixture.Material, "/Game/Materiales/Ladrillo", Error));
    FARO_EXPECT(Fixture.Registry.FindByPath(OldPath.View()) == nullptr);
    FARO_EXPECT(Fixture.IdOf("/Game/Materiales/Ladrillo") == Fixture.Material);
    // La ruta antigua sigue llevando al asset durante la sesión.
    const FAssetInfo* const Old = Fixture.Registry.FindByReference(FString::Printf("{}.fasset", OldPath).View());
    FARO_EXPECT(Old != nullptr && Old->Header.Id == Fixture.Material);
    FARO_EXPECT(Fixture.Registry.FindBrokenDependencies().empty());

    // En disco también: una lectura desde cero encuentra lo mismo, con la ruta nueva en quien lo usa.
    FAssetRegistry Fresh(Fixture.Files);
    FARO_EXPECT(Fresh.Scan().empty() && Fresh.Num() == 3 && Fresh.FindBrokenDependencies().empty());
    const FAssetInfo* const Mesh = Fresh.Find(Fixture.Mesh);
    FARO_EXPECT(Mesh != nullptr && Mesh->Header.Dependencies.at(0).LastKnownPath == "/Game/Materiales/Ladrillo");

    // Sitio ocupado: nada cambia. Solo mayúsculas: sí se puede.
    FARO_EXPECT(!Fixture.Registry.MoveAsset(Fixture.Texture, "/Game/Materiales/ladrillo", Error) && !Error.IsEmpty());
    FARO_EXPECT(Fixture.Registry.MoveAsset(Fixture.Material, "/Game/Materiales/LADRILLO", Error));
    FARO_EXPECT(Fixture.Registry.Find(Fixture.Material)->Path == "/Game/Materiales/LADRILLO");
}

FARO_TEST(Asset, MoverCarpeta)
{
    FHouseFixture Fixture(L"MoverCarpeta");
    FString Error;
    FARO_EXPECT(!Fixture.Registry.MoveFolder("/Game", "/Game/Otra", Error));
    FARO_EXPECT(!Fixture.Registry.MoveFolder("/Game/Casas", "/Game/Casas/Dentro", Error));
    FARO_EXPECT(Fixture.Registry.MoveFolder("/Game/Casas", "/Game/Pueblo/Viviendas", Error));
    FARO_EXPECT(IsPathInside(Fixture.Registry.Find(Fixture.Mesh)->Path.View(), "/game/pueblo/viviendas"));
    FARO_EXPECT(Fixture.Registry.Find(Fixture.Mesh)->Header.Sources.at(0).Path == "/Game/Pueblo/Viviendas/casa.obj");
    FARO_EXPECT(FAssetSourceMonitor::FindModified(Fixture.Registry).empty());
    FARO_EXPECT(Fixture.Importer.Reimport(Fixture.Mesh, Fixture.Result));
    const std::vector<FString> Folders = Fixture.Registry.GetFolders();
    FARO_EXPECT(Folders == (std::vector<FString>{"/Game", "/Game/Pueblo", "/Game/Pueblo/Viviendas"}));
    FARO_EXPECT(Fixture.Registry.CreateFolder("/Game/Vacía", Error) && !Fixture.Registry.CreateFolder("/Game/vacía", Error));
}

FARO_TEST(Asset, BorrarDejaReferenciaRotaLegible)
{
    FHouseFixture Fixture(L"Borrar");
    FString Error;
    const FString MaterialName = Fixture.Registry.Find(Fixture.Material)->GetName();
    // Si no se puede borrar, el asset sigue registrado.
    FARO_EXPECT(!Fixture.Registry.DeleteAsset(Fixture.Material, [](const auto&) { return false; }, Error));
    FARO_EXPECT(Fixture.Registry.Find(Fixture.Material) != nullptr);
    FARO_EXPECT(Fixture.Registry.GetReferencers(Fixture.Material) == std::vector<FGuid>{Fixture.Mesh});
    FARO_EXPECT(Fixture.Registry.DeleteAsset(Fixture.Material, RemoveForTest, Error));
    const std::vector<FBrokenDependency> Broken = Fixture.Registry.FindBrokenDependencies();
    FARO_EXPECT(Broken.size() == 1);
    const FString Text = DescribeBrokenDependency(Fixture.Registry, Broken.at(0));
    FARO_EXPECT(Text.Contains(MaterialName.View()) && Text.Contains(Fixture.Registry.Find(Fixture.Mesh)->GetName().View()));

    // Sin su material, la malla se sigue pudiendo dibujar y avisa.
    Renderer::FMeshData Mesh;
    std::vector<FString> Warnings;
    const FAssetLoader Loader = [&](const FGuid& Id, FAsset& Out, FString& OutError) { return Fixture.Registry.Load(Id, Out, OutError); };
    FARO_EXPECT(BuildRenderMesh(Fixture.Mesh, Loader, Mesh, Warnings, Error) && Mesh.IsValid() && Warnings.size() == 1);

    FARO_EXPECT(!Fixture.Registry.DeleteFolder("/Game", RemoveForTest, Error));
    FARO_EXPECT(Fixture.Registry.DeleteFolder("/Game/Casas", RemoveForTest, Error) && Fixture.Registry.Num() == 0);
}

FARO_TEST(Asset, CocinarYCargar)
{
    FHouseFixture Fixture(L"Cocinar");
    const std::filesystem::path Out = Fixture.Root / L"Cocinado";
    FCookResult Cook;
    FARO_EXPECT(!CookAssets(Fixture.Registry, Fixture.Root / L"Contenido" / L"Dentro", Cook) && !Cook.Error.IsEmpty());
    FARO_EXPECT(CookAssets(Fixture.Registry, Out, Cook) && Cook.AssetCount == 3 && Cook.Bytes > 0 && Cook.Warnings.empty());

    FCookedAssets Cooked;
    FString Error;
    FARO_EXPECT(Cooked.Open(Out, Error) && Cooked.GetEntries().size() == 3);
    const FAssetInfo* const Info = Fixture.Registry.Find(Fixture.Mesh);
    const FCookedAssets::FEntry* const Entry = Cooked.FindByPath(FString::Printf("{}.fasset", Info->Path.ToUpper().ToLower()).View());
    FARO_EXPECT(Entry != nullptr && Entry->Id == Fixture.Mesh && Entry->Type == EAssetType::StaticMesh);
    FAsset Asset;
    FARO_EXPECT(Cooked.Load(Fixture.Mesh, Asset, Error) && Asset.Payload == Fixture.Load(Fixture.Mesh).Payload);
    FARO_EXPECT(Asset.Header.Sources.empty());
    size_t TextFiles = 0;
    for (const auto& File : std::filesystem::recursive_directory_iterator(Out))
    {
        TextFiles += File.path().extension() == L".json" ? 1 : 0;
    }
    FARO_EXPECT(TextFiles == 0);

    // La malla cocinada llega con su material y su textura.
    Renderer::FMeshData Mesh;
    std::vector<FString> Warnings;
    const FAssetLoader Loader = [&](const FGuid& Id, FAsset& OutAsset, FString& OutError) { return Cooked.Load(Id, OutAsset, OutError); };
    FARO_EXPECT(BuildRenderMesh(Fixture.Mesh, Loader, Mesh, Warnings, Error) && Warnings.empty());
    FARO_EXPECT(Mesh.Materials.at(0).BaseColorTexture.Decoded != nullptr && Mesh.Materials[0].BaseColorTexture.Decoded->GetWidth() == 4);

    // Volver a cocinar quita lo que ya no existe, avisa de lo roto y no toca archivos ajenos.
    WriteFile(Out / L"Game" / L"mio.txt", "hola");
    FARO_EXPECT(Fixture.Registry.DeleteAsset(Fixture.Texture, RemoveForTest, Error));
    FARO_EXPECT(CookAssets(Fixture.Registry, Out, Cook) && Cook.AssetCount == 2 && Cook.Warnings.size() == 1);
    FARO_EXPECT(Cooked.Open(Out, Error) && !Cooked.Load(Fixture.Texture, Asset, Error));
    FARO_EXPECT(std::filesystem::exists(Out / L"Game" / L"mio.txt"));
    size_t Binaries = 0;
    for (const auto& File : std::filesystem::recursive_directory_iterator(Out))
    {
        Binaries += File.path().extension() == L".fasset" ? 1 : 0;
    }
    FARO_EXPECT(Binaries == 2);

    WriteFile(Out / CookedIndexName, "FINXroto");
    FARO_EXPECT(!Cooked.Open(Out, Error) && Cooked.GetEntries().empty());
}

// La música OGG se queda comprimida, y leerla por trozos da lo mismo que descomprimirla entera.
FARO_TEST(Asset, OggComprimido)
{
    FFixture Fixture(L"OggComprimido");
    WriteFile(Fixture.Sources / L"musica.ogg", MakeOgg(40));
    FString Error;
    Audio::FSoundData Whole;
    FARO_EXPECT(Fixture.Import(L"musica.ogg") && ReadSoundPayload(Fixture.Load(Fixture.Result.MainAsset).Payload, Whole, Error) && !Whole.IsStreamed());
    FARO_EXPECT(Fixture.Import(L"musica.ogg", {.bStreamOgg = true}));
    const FAsset Asset = Fixture.Load(Fixture.Result.MainAsset);
    auto Streamed = std::make_shared<Audio::FSoundData>();
    FARO_EXPECT(ReadSoundPayload(Asset.Payload, *Streamed, Error) && Streamed->IsStreamed() && Asset.Header.Settings.bStreamOgg);
    FARO_EXPECT(Streamed->GetFrameCount() == Whole.GetFrameCount() && Streamed->GetPeak() == Whole.GetPeak());

    const std::unique_ptr<Audio::FSoundReader> Reader = Audio::FSoundReader::Open(Streamed);
    std::vector<int16> All;
    std::vector<int16> Chunk(333);
    while (const size_t Got = Reader != nullptr ? Reader->Read(Chunk, false) : 0)
    {
        All.insert(All.end(), Chunk.begin(), Chunk.begin() + static_cast<std::ptrdiff_t>(Got));
    }
    FARO_EXPECT(All == Whole.Samples);
    Reader->Seek(1000);
    FARO_EXPECT(Reader->Read(Chunk, false) == 333 && std::equal(Chunk.begin(), Chunk.end(), Whole.Samples.begin() + 1000));

    // Texto y binario conservan la opción; un comprimido dañado no se acepta.
    FAsset Copy;
    FARO_EXPECT(ReadAssetText(WriteAssetText(Asset).View(), Copy, Error) && Copy == Asset);
    FARO_EXPECT(ReadAssetBinary(WriteAssetBinary(Asset), Copy, Error) && Copy == Asset);
    Audio::FSoundData Broken;
    FARO_EXPECT(!ReadSoundPayload(std::span(Asset.Payload).first(Asset.Payload.size() - 1), Broken, Error));
}

FARO_TEST(Asset, SoundCue)
{
    Audio::FSoundCue Cue;
    Cue.Root.Children = {{.Sound = FGuid::NewGuid()}, {.Type = Audio::ESoundCueNode::Pitch, .MinSemitones = -1, .VolumePercent = 80, .Children = {{.Sound = FGuid::NewGuid()}}}};
    const std::vector<uint8> Bytes = WriteSoundCuePayload(Cue);
    Audio::FSoundCue Loaded;
    FString Error;
    FARO_EXPECT(ReadSoundCuePayload(Bytes, Loaded, Error) && Loaded == Cue);
    // Cortado por cualquier sitio, o con basura: error, nunca un bloqueo.
    for (size_t Size = 0; Size < Bytes.size(); ++Size)
    {
        FARO_EXPECT(!ReadSoundCuePayload(std::span(Bytes).first(Size), Loaded, Error));
    }
    const std::vector<uint8> Garbage(400, uint8{1});
    FARO_EXPECT(!ReadSoundCuePayload(Garbage, Loaded, Error));
}
