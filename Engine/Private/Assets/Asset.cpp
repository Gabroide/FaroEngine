// Asset.cpp — ver Asset.h.
#include "Assets/Asset.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <optional>
#include <system_error>

#include "Json/Json.h"
#include "Serialization/MemoryArchive.h"
#include "String/Text.h"

FARO_DEFINE_LOG_CATEGORY(LogAssets, Log);

namespace Faro
{
    namespace
    {
        constexpr uint32 BinaryMagic = 0x54534146; // "FAST" leído como little-endian
        constexpr uint32 AssetVersion = 1;
        constexpr size_t PrefixSize = 12;               // firma, versión y tamaño de cabecera
        constexpr uint32 MaxHeaderSize = 16 * 1024 * 1024; // un archivo dañado no debe pedir gigas
        constexpr uint64 FnvOffset = 14695981039346656037ull;
        constexpr uint64 FnvPrime = 1099511628211ull;
        constexpr size_t Base64LineLength = 120;

        [[nodiscard]] std::filesystem::path WithExtension(const std::filesystem::path& BasePath, std::string_view Extension)
        {
            // No replace_extension: "Casa.v2" perdería ".v2".
            std::filesystem::path Result = BasePath;
            Result += FString(Extension).ToWide();
            return Result;
        }

        bool ReadWholeFile(const std::filesystem::path& Path, std::vector<uint8>& Out)
        {
            std::ifstream File(Path, std::ios::binary | std::ios::ate);
            const std::streamoff Size = File ? static_cast<std::streamoff>(File.tellg()) : -1;
            if (Size < 0)
            {
                return false;
            }
            Out.resize(static_cast<size_t>(Size));
            File.seekg(0);
            return Size == 0 || static_cast<bool>(File.read(reinterpret_cast<char*>(Out.data()), Size));
        }

        bool WriteTemporary(const std::filesystem::path& Path, std::span<const uint8> Data)
        {
            std::ofstream File(Path, std::ios::binary | std::ios::trunc);
            File.write(reinterpret_cast<const char*>(Data.data()), static_cast<std::streamsize>(Data.size()));
            File.close(); // aquí aparecen los errores de disco lleno
            return !File.fail();
        }

        bool ReplaceFileWith(const std::filesystem::path& Path, std::span<const uint8> Data)
        {
            const std::filesystem::path Temporary = WithExtension(Path, ".tmp");
            std::error_code Error;
            if (WriteTemporary(Temporary, Data))
            {
                std::filesystem::rename(Temporary, Path, Error);
                if (!Error)
                {
                    return true;
                }
            }
            std::filesystem::remove(Temporary, Error);
            return false;
        }

        [[nodiscard]] std::span<const uint8> AsBytes(std::string_view Text) noexcept
        {
            return {reinterpret_cast<const uint8*>(Text.data()), Text.size()};
        }

        // --- Texto auxiliar --------------------------------------------------------------------
        // Los hash van como texto hexadecimal: un número JSON es un double y perdería bits.
        [[nodiscard]] FString HashToText(uint64 Hash) { return FString::Printf("{:016x}", Hash); }

        bool TextToHash(std::string_view Text, uint64& Out) noexcept
        {
            const std::from_chars_result Result = std::from_chars(Text.data(), Text.data() + Text.size(), Out, 16);
            return Text.size() == 16 && Result.ec == std::errc() && Result.ptr == Text.data() + Text.size();
        }

        [[nodiscard]] std::string EncodeBase64(std::span<const uint8> Data)
        {
            static constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            std::string Out;
            Out.reserve((Data.size() + 2) / 3 * 4);
            for (size_t Index = 0; Index < Data.size(); Index += 3)
            {
                const size_t Count = std::min<size_t>(3, Data.size() - Index);
                const uint32 Group = (uint32{Data[Index]} << 16) | (Count > 1 ? uint32{Data[Index + 1]} << 8 : 0u) |
                                     (Count > 2 ? uint32{Data[Index + 2]} : 0u);
                Out += Alphabet[Group >> 18];
                Out += Alphabet[(Group >> 12) & 63];
                Out += Count > 1 ? Alphabet[(Group >> 6) & 63] : '=';
                Out += Count > 2 ? Alphabet[Group & 63] : '=';
            }
            return Out;
        }

        // Añade a Out lo que codifica Text, que debe ser un múltiplo de 4 caracteres.
        bool DecodeBase64(std::string_view Text, std::vector<uint8>& Out)
        {
            if (Text.size() % 4 != 0)
            {
                return false;
            }
            const auto Value = [](char C) -> int32
            {
                if (C >= 'A' && C <= 'Z') { return C - 'A'; }
                if (C >= 'a' && C <= 'z') { return C - 'a' + 26; }
                if (C >= '0' && C <= '9') { return C - '0' + 52; }
                return C == '+' ? 62 : C == '/' ? 63 : -1;
            };
            for (size_t Index = 0; Index < Text.size(); Index += 4)
            {
                const bool bLast = Index + 4 == Text.size();
                const int32 Padding = !bLast || Text[Index + 3] != '=' ? 0 : Text[Index + 2] == '=' ? 2 : 1;
                uint32 Group = 0;
                for (size_t Offset = 0; Offset < 4; ++Offset)
                {
                    const int32 Bits = static_cast<int32>(Offset) >= 4 - Padding ? 0 : Value(Text[Index + Offset]);
                    if (Bits < 0)
                    {
                        return false;
                    }
                    Group = (Group << 6) | static_cast<uint32>(Bits);
                }
                Out.push_back(static_cast<uint8>(Group >> 16));
                if (Padding < 2) { Out.push_back(static_cast<uint8>((Group >> 8) & 255)); }
                if (Padding < 1) { Out.push_back(static_cast<uint8>(Group & 255)); }
            }
            return true;
        }

        // --- Cabecera binaria --------------------------------------------------------------------
        struct FBinaryInfo
        {
            uint64 TextHash = 0;
            uint64 PayloadSize = 0;
            uint64 PayloadHash = 0;
        };

        void WriteHeader(FMemoryWriter& Writer, const FAssetHeader& Header, const FBinaryInfo& Info)
        {
            Writer.WriteBytes(Header.Id.Bytes.data(), Header.Id.Bytes.size());
            Writer.WriteValue(static_cast<uint8>(Header.Type));
            Writer.WriteValue(Info.TextHash);
            Writer.WriteValue(Info.PayloadSize);
            Writer.WriteValue(Info.PayloadHash);
            Writer.WriteValue(static_cast<uint32>(Header.Sources.size()));
            for (const FAssetSourceFile& Source : Header.Sources)
            {
                Writer.WriteString(Source.Path.View());
                Writer.WriteValue(Source.Hash);
            }
            Writer.WriteString(Header.SubObject.View());
            Writer.WriteValue(Header.Settings.UnitScale);
            for (const bool bFlag : {Header.Settings.bRecomputeNormals, Header.Settings.bImportMaterials,
                                     Header.Settings.bGenerateMipmaps})
            {
                Writer.WriteValue(static_cast<uint8>(bFlag ? 1 : 0));
            }
            // Los dos ajustes de sonido comparten byte: así los archivos anteriores a bStreamOgg siguen valiendo.
            Writer.WriteValue(static_cast<uint8>((Header.Settings.bForceMono ? 1 : 0) | (Header.Settings.bStreamOgg ? 2 : 0)));
            Writer.WriteValue(static_cast<uint32>(Header.Dependencies.size()));
            for (const FAssetDependency& Dependency : Header.Dependencies)
            {
                Writer.WriteBytes(Dependency.Id.Bytes.data(), Dependency.Id.Bytes.size());
                Writer.WriteString(Dependency.LastKnownPath.View());
            }
        }

        bool CheckHeader(const FAssetHeader& Header, FString& OutError)
        {
            if (!Header.Id.IsValid())
            {
                OutError = FARO_TEXT("Assets", "AssetSinId", "el asset no tiene un identificador válido.").ToString();
                return false;
            }
            if (Header.Type == EAssetType::Unknown || Header.Type > LastAssetType)
            {
                OutError = FARO_TEXT("Assets", "AssetTipoDesconocido", "el tipo de asset es desconocido.").ToString();
                return false;
            }
            if (!std::isfinite(Header.Settings.UnitScale) || Header.Settings.UnitScale <= 0.0f)
            {
                OutError = FARO_TEXT("Assets", "AssetEscala", "la escala de importación no es un número positivo.").ToString();
                return false;
            }
            return true;
        }

        bool ReadHeader(FMemoryReader& Reader, FAssetHeader& Out, FBinaryInfo& Info, FString& OutError)
        {
            Out = FAssetHeader{};
            Reader.ReadBytes(Out.Id.Bytes.data(), Out.Id.Bytes.size());
            Out.Type = static_cast<EAssetType>(Reader.ReadValue<uint8>());
            Info.TextHash = Reader.ReadValue<uint64>();
            Info.PayloadSize = Reader.ReadValue<uint64>();
            Info.PayloadHash = Reader.ReadValue<uint64>();
            // Los recuentos no se usan para reservar: si mienten, el lector se queda sin datos y para.
            const uint32 SourceCount = Reader.ReadValue<uint32>();
            for (uint32 Index = 0; Index < SourceCount && !Reader.HasError(); ++Index)
            {
                FAssetSourceFile Source;
                Source.Path = Reader.ReadString();
                Source.Hash = Reader.ReadValue<uint64>();
                Out.Sources.push_back(std::move(Source));
            }
            Out.SubObject = Reader.ReadString();
            Out.Settings.UnitScale = Reader.ReadValue<float>();
            for (bool* const Flag : {&Out.Settings.bRecomputeNormals, &Out.Settings.bImportMaterials,
                                     &Out.Settings.bGenerateMipmaps})
            {
                *Flag = Reader.ReadValue<uint8>() != 0;
            }
            const uint8 SoundFlags = Reader.ReadValue<uint8>();
            Out.Settings.bForceMono = (SoundFlags & 1) != 0;
            Out.Settings.bStreamOgg = (SoundFlags & 2) != 0;
            const uint32 DependencyCount = Reader.ReadValue<uint32>();
            for (uint32 Index = 0; Index < DependencyCount && !Reader.HasError(); ++Index)
            {
                FAssetDependency Dependency;
                Reader.ReadBytes(Dependency.Id.Bytes.data(), Dependency.Id.Bytes.size());
                Dependency.LastKnownPath = Reader.ReadString();
                Out.Dependencies.push_back(std::move(Dependency));
            }
            if (Reader.HasError())
            {
                OutError = FARO_TEXT("Assets", "AssetCabeceraIncompleta", "la cabecera del archivo está incompleta o dañada.").ToString();
                return false;
            }
            return CheckHeader(Out, OutError);
        }

        // Comprueba firma y versión; devuelve el tamaño de la cabecera.
        bool ReadPrefix(FMemoryReader& Reader, uint32& OutHeaderSize, FString& OutError)
        {
            const uint32 Magic = Reader.ReadValue<uint32>();
            const uint32 Version = Reader.ReadValue<uint32>();
            OutHeaderSize = Reader.ReadValue<uint32>();
            if (Reader.HasError() || Magic != BinaryMagic)
            {
                OutError = FARO_TEXT("Assets", "AssetNoFasset", "no es un archivo .fasset.").ToString();
                return false;
            }
            if (Version != AssetVersion)
            {
                OutError = FormatText(FARO_TEXT("Assets", "AssetVersion", "la versión {} del formato no es compatible con este motor (versión {})."), Version,
                                           AssetVersion);
                return false;
            }
            if (OutHeaderSize > MaxHeaderSize)
            {
                OutError = FARO_TEXT("Assets", "AssetCabeceraDanada", "la cabecera del archivo está dañada.").ToString();
                return false;
            }
            return true;
        }

        // Lee del disco solo la cabecera del binario.
        bool ReadBinaryHeaderFile(const std::filesystem::path& Path, FAssetHeader& Out, FBinaryInfo& Info, FString& OutError)
        {
            std::ifstream File(Path, std::ios::binary);
            std::vector<uint8> Bytes(PrefixSize);
            if (!File.read(reinterpret_cast<char*>(Bytes.data()), PrefixSize))
            {
                OutError = FARO_TEXT("Assets", "AssetIlegible", "el archivo no se puede leer o está incompleto.").ToString();
                return false;
            }
            uint32 HeaderSize = 0;
            FMemoryReader Prefix(Bytes);
            if (!ReadPrefix(Prefix, HeaderSize, OutError))
            {
                return false;
            }
            std::vector<uint8> HeaderBytes(HeaderSize);
            if (!File.read(reinterpret_cast<char*>(HeaderBytes.data()), HeaderSize))
            {
                OutError = FARO_TEXT("Assets", "AssetIncompleto", "el archivo está incompleto.").ToString();
                return false;
            }
            FMemoryReader Reader(HeaderBytes);
            if (!ReadHeader(Reader, Out, Info, OutError))
            {
                return false;
            }
            // Un binario cortado por los datos no vale: el texto debe poder sustituirlo.
            std::error_code Error;
            if (std::filesystem::file_size(Path, Error) != PrefixSize + uint64{HeaderSize} + Info.PayloadSize || Error)
            {
                OutError = FARO_TEXT("Assets", "AssetIncompleto", "el archivo está incompleto.").ToString();
                return false;
            }
            return true;
        }

        // Decide qué archivo manda, regenera el que falte o esté anticuado y deja en Header la
        // cabecera. Si ha tenido que cargar el asset entero, lo deja en Loaded.
        bool Synchronize(const std::filesystem::path& BasePath, FAssetHeader& Header, std::optional<FAsset>& Loaded, FString& OutError)
        {
            const std::filesystem::path BinaryPath = WithExtension(BasePath, AssetExtension);
            const std::filesystem::path TextPath = WithExtension(BasePath, AssetTextExtension);
            std::error_code Error;
            const bool bHasText = std::filesystem::exists(TextPath, Error);
            const bool bHasBinary = std::filesystem::exists(BinaryPath, Error);
            if (!bHasText && !bHasBinary)
            {
                OutError = FARO_TEXT("Assets", "AssetNoExiste", "el asset no existe.").ToString();
                return false;
            }

            FBinaryInfo Info;
            FString BinaryError;
            const bool bBinaryValid = bHasBinary && ReadBinaryHeaderFile(BinaryPath, Header, Info, BinaryError);
            if (!bHasText)
            {
                std::vector<uint8> Bytes;
                FAsset Asset;
                if (!bBinaryValid || !ReadWholeFile(BinaryPath, Bytes) || !ReadAssetBinary(Bytes, Asset, BinaryError))
                {
                    OutError = BinaryError.IsEmpty() ? FARO_TEXT("Assets", "AssetNoSeLee", "el archivo no se puede leer.").ToString() : BinaryError;
                    return false;
                }
                if (!SaveAsset(BasePath, Asset, BinaryError))
                {
                    FARO_LOG(LogAssets, Warning, "No se ha podido crear el texto equivalente: {}", BinaryError);
                }
                Header = Asset.Header;
                Loaded = std::move(Asset);
                return true;
            }

            // La fecha evita leer todos los textos al arrancar. SaveAsset escribe el binario el último, así
            // que un texto más reciente lo ha tocado otro programa (git, un editor de texto).
            if (bBinaryValid)
            {
                const auto TextTime = std::filesystem::last_write_time(TextPath, Error);
                const auto BinaryTime = std::filesystem::last_write_time(BinaryPath, Error);
                if (TextTime <= BinaryTime)
                {
                    return true;
                }
            }
            std::vector<uint8> TextBytes;
            if (!ReadWholeFile(TextPath, TextBytes))
            {
                OutError = FARO_TEXT("Assets", "AssetTextoIlegible", "el texto del asset no se puede leer.").ToString();
                return bBinaryValid;
            }
            const std::string_view Text(reinterpret_cast<const char*>(TextBytes.data()), TextBytes.size());
            const uint64 TextHash = HashAssetText(Text);
            if (bBinaryValid && Info.TextHash == TextHash)
            {
                return true;
            }
            FAsset Asset;
            FString TextError;
            if (!ReadAssetText(Text, Asset, TextError))
            {
                // No se usa el binario anterior en silencio: el usuario debe saber que su texto está mal
                // (por ejemplo, con marcas de conflicto de git).
                OutError = FormatText(FARO_TEXT("Assets", "AssetTextoMal", "el texto equivalente no es válido: {}"), TextError);
                return false;
            }
            // El texto se deja como está: puede tener otro sangrado y no hay por qué reescribirlo.
            if (!ReplaceFileWith(BinaryPath, WriteAssetBinary(Asset, TextHash)))
            {
                FARO_LOG(LogAssets, Warning, "No se ha podido regenerar {}.", FString::FromWide(BinaryPath.wstring()));
            }
            Header = Asset.Header;
            Loaded = std::move(Asset);
            return true;
        }
    }

    const char* GetAssetTypeName(EAssetType Type) noexcept
    {
        switch (Type)
        {
        case EAssetType::StaticMesh: return "StaticMesh";
        case EAssetType::Material: return "Material";
        case EAssetType::Texture: return "Texture";
        case EAssetType::Sound: return "Sound";
        case EAssetType::SoundCue: return "SoundCue";
        case EAssetType::Graph: return "Graph";
        case EAssetType::Widget: return "Widget";
        case EAssetType::AnimStateMachine: return "AnimStateMachine";
        case EAssetType::ParticleSystem: return "ParticleSystem";
        case EAssetType::LevelSequence: return "LevelSequence";
        case EAssetType::Unknown: break;
        }
        return "Unknown";
    }

    EAssetType ParseAssetType(std::string_view Name) noexcept
    {
        for (const EAssetType Type : {EAssetType::StaticMesh, EAssetType::Material, EAssetType::Texture, EAssetType::Sound,
                                      EAssetType::SoundCue, EAssetType::Graph, EAssetType::Widget, EAssetType::AnimStateMachine,
                                      EAssetType::ParticleSystem, EAssetType::LevelSequence})
        {
            if (Name == GetAssetTypeName(Type))
            {
                return Type;
            }
        }
        return EAssetType::Unknown;
    }

    uint64 HashBytes(std::span<const uint8> Data) noexcept
    {
        uint64 Hash = FnvOffset;
        for (const uint8 Byte : Data)
        {
            Hash = (Hash ^ Byte) * FnvPrime;
        }
        return Hash;
    }

    uint64 HashAssetText(std::string_view Text) noexcept
    {
        uint64 Hash = FnvOffset;
        for (const char Character : Text)
        {
            if (Character != '\r')
            {
                Hash = (Hash ^ static_cast<uint8>(Character)) * FnvPrime;
            }
        }
        return Hash;
    }

    bool HashFile(const std::filesystem::path& Path, uint64& OutHash)
    {
        std::vector<uint8> Bytes;
        if (!ReadWholeFile(Path, Bytes))
        {
            return false;
        }
        OutHash = HashBytes(Bytes);
        return true;
    }

    std::vector<uint8> WriteAssetBinary(const FAsset& Asset, uint64 TextHash)
    {
        FMemoryWriter Writer;
        Writer.WriteValue(BinaryMagic);
        Writer.WriteValue(AssetVersion);
        const size_t SizeOffset = Writer.ReserveUInt32();
        WriteHeader(Writer, Asset.Header, FBinaryInfo{TextHash, Asset.Payload.size(), HashBytes(Asset.Payload)});
        Writer.PatchUInt32(SizeOffset, static_cast<uint32>(Writer.Tell() - PrefixSize));
        Writer.WriteBytes(Asset.Payload.data(), Asset.Payload.size());
        return Writer.TakeBuffer();
    }

    bool ReadAssetBinary(std::span<const uint8> Data, FAsset& Out, FString& OutError, uint64* OutTextHash)
    {
        FMemoryReader Prefix(Data);
        uint32 HeaderSize = 0;
        if (!ReadPrefix(Prefix, HeaderSize, OutError))
        {
            return false;
        }
        if (HeaderSize > Prefix.Remaining())
        {
            OutError = FARO_TEXT("Assets", "AssetIncompleto", "el archivo está incompleto.").ToString();
            return false;
        }
        FAsset Result;
        FBinaryInfo Info;
        FMemoryReader Reader(Data.subspan(PrefixSize, HeaderSize));
        if (!ReadHeader(Reader, Result.Header, Info, OutError))
        {
            return false;
        }
        const std::span<const uint8> Payload = Data.subspan(PrefixSize + HeaderSize);
        if (Payload.size() != Info.PayloadSize || HashBytes(Payload) != Info.PayloadHash)
        {
            OutError = FARO_TEXT("Assets", "AssetDatosDanados", "los datos del archivo están incompletos o dañados.").ToString();
            return false;
        }
        Result.Payload.assign(Payload.begin(), Payload.end());
        Out = std::move(Result);
        if (OutTextHash != nullptr)
        {
            *OutTextHash = Info.TextHash;
        }
        return true;
    }

    FString WriteAssetText(const FAsset& Asset)
    {
        const FAssetHeader& Header = Asset.Header;
        FJsonValue Root = FJsonValue::MakeObject();
        Root.Add("Version", FJsonValue::MakeNumber(AssetVersion));
        Root.Add("Id", FJsonValue::MakeString(Header.Id.ToString()));
        Root.Add("Type", FJsonValue::MakeString(GetAssetTypeName(Header.Type)));

        FJsonValue& Sources = Root.Add("Sources", FJsonValue::MakeArray());
        for (const FAssetSourceFile& Source : Header.Sources)
        {
            FJsonValue& Item = Sources.Add(FJsonValue::MakeObject());
            Item.Add("Path", FJsonValue::MakeString(Source.Path));
            Item.Add("Hash", FJsonValue::MakeString(HashToText(Source.Hash)));
        }
        Root.Add("SubObject", FJsonValue::MakeString(Header.SubObject));

        FJsonValue& Settings = Root.Add("ImportSettings", FJsonValue::MakeObject());
        Settings.Add("UnitScale", FJsonValue::MakeNumber(Header.Settings.UnitScale));
        Settings.Add("RecomputeNormals", FJsonValue::MakeBool(Header.Settings.bRecomputeNormals));
        Settings.Add("ImportMaterials", FJsonValue::MakeBool(Header.Settings.bImportMaterials));
        Settings.Add("GenerateMipmaps", FJsonValue::MakeBool(Header.Settings.bGenerateMipmaps));
        Settings.Add("ForceMono", FJsonValue::MakeBool(Header.Settings.bForceMono));
        if (Header.Settings.bStreamOgg) // solo si se usa: no cambia el texto de los assets que ya existían
        {
            Settings.Add("StreamOgg", FJsonValue::MakeBool(true));
        }

        FJsonValue& Dependencies = Root.Add("Dependencies", FJsonValue::MakeArray());
        for (const FAssetDependency& Dependency : Header.Dependencies)
        {
            FJsonValue& Item = Dependencies.Add(FJsonValue::MakeObject());
            Item.Add("Id", FJsonValue::MakeString(Dependency.Id.ToString()));
            Item.Add("Path", FJsonValue::MakeString(Dependency.LastKnownPath));
        }

        Root.Add("PayloadHash", FJsonValue::MakeString(HashToText(HashBytes(Asset.Payload))));
        FJsonValue& Payload = Root.Add("Payload", FJsonValue::MakeArray());
        const std::string Encoded = EncodeBase64(Asset.Payload);
        for (size_t Offset = 0; Offset < Encoded.size(); Offset += Base64LineLength)
        {
            Payload.Add(FJsonValue::MakeString(FString(std::string_view(Encoded).substr(Offset, Base64LineLength))));
        }
        return Root.ToString();
    }

    bool ReadAssetText(std::string_view Text, FAsset& Out, FString& OutError)
    {
        if (Text.starts_with("\xEF\xBB\xBF"))
        {
            Text.remove_prefix(3);
        }
        FJsonValue Root;
        if (!FJsonValue::Parse(Text, Root, &OutError))
        {
            return false;
        }
        static const FJsonValue Missing; // nulo: sus accesos devuelven valores por defecto
        const auto Field = [](const FJsonValue& Object, std::string_view Key) -> const FJsonValue&
        {
            const FJsonValue* const Value = Object.Find(Key);
            return Value != nullptr ? *Value : Missing;
        };
        if (!Root.IsObject() || Field(Root, "Version").AsNumber() != AssetVersion)
        {
            OutError = FARO_TEXT("Assets", "AssetTextoVersion", "falta la versión del formato o no es compatible con este motor.").ToString();
            return false;
        }

        FAsset Result;
        FAssetHeader& Header = Result.Header;
        if (!FGuid::Parse(Field(Root, "Id").AsString().View(), Header.Id))
        {
            OutError = FARO_TEXT("Assets", "AssetTextoId", "el identificador «Id» no es válido.").ToString();
            return false;
        }
        Header.Type = ParseAssetType(Field(Root, "Type").AsString().View());
        const FJsonValue& Sources = Field(Root, "Sources");
        for (int32 Index = 0; Index < Sources.Num(); ++Index)
        {
            FAssetSourceFile Source;
            Source.Path = Field(Sources.GetChild(Index), "Path").AsString();
            if (!TextToHash(Field(Sources.GetChild(Index), "Hash").AsString().View(), Source.Hash))
            {
                OutError = FormatText(FARO_TEXT("Assets", "AssetTextoHash", "el hash del archivo de origen {} no es válido."), Index + 1);
                return false;
            }
            Header.Sources.push_back(std::move(Source));
        }
        Header.SubObject = Field(Root, "SubObject").AsString();

        const FJsonValue& Settings = Field(Root, "ImportSettings");
        const FAssetImportSettings Defaults;
        Header.Settings.UnitScale = static_cast<float>(Field(Settings, "UnitScale").AsNumber(Defaults.UnitScale));
        Header.Settings.bRecomputeNormals = Field(Settings, "RecomputeNormals").AsBool(Defaults.bRecomputeNormals);
        Header.Settings.bImportMaterials = Field(Settings, "ImportMaterials").AsBool(Defaults.bImportMaterials);
        Header.Settings.bGenerateMipmaps = Field(Settings, "GenerateMipmaps").AsBool(Defaults.bGenerateMipmaps);
        Header.Settings.bForceMono = Field(Settings, "ForceMono").AsBool(Defaults.bForceMono);
        Header.Settings.bStreamOgg = Field(Settings, "StreamOgg").AsBool(Defaults.bStreamOgg);

        const FJsonValue& Dependencies = Field(Root, "Dependencies");
        for (int32 Index = 0; Index < Dependencies.Num(); ++Index)
        {
            FAssetDependency Dependency;
            Dependency.LastKnownPath = Field(Dependencies.GetChild(Index), "Path").AsString();
            if (!FGuid::Parse(Field(Dependencies.GetChild(Index), "Id").AsString().View(), Dependency.Id))
            {
                OutError = FormatText(FARO_TEXT("Assets", "AssetTextoDependencia", "el identificador de la dependencia {} no es válido."), Index + 1);
                return false;
            }
            Header.Dependencies.push_back(std::move(Dependency));
        }

        const FJsonValue& Payload = Field(Root, "Payload");
        for (int32 Index = 0; Index < Payload.Num(); ++Index)
        {
            if (!DecodeBase64(Payload.GetChild(Index).AsString().View(), Result.Payload))
            {
                OutError = FormatText(FARO_TEXT("Assets", "AssetTextoBase64", "la línea {} de los datos no es base64 válido."), Index + 1);
                return false;
            }
        }
        uint64 PayloadHash = 0;
        if (!TextToHash(Field(Root, "PayloadHash").AsString().View(), PayloadHash) || PayloadHash != HashBytes(Result.Payload))
        {
            OutError = FARO_TEXT("Assets", "AssetTextoDatos", "los datos no coinciden con su hash: están incompletos o dañados.").ToString();
            return false;
        }
        if (!CheckHeader(Header, OutError))
        {
            return false;
        }
        Out = std::move(Result);
        return true;
    }

    bool SaveAsset(const std::filesystem::path& BasePath, const FAsset& Asset, FString& OutError)
    {
        if (!CheckHeader(Asset.Header, OutError))
        {
            return false;
        }
        std::error_code Error;
        std::filesystem::create_directories(BasePath.parent_path(), Error);
        const FString Text = WriteAssetText(Asset);
        // Primero el texto: si falla el binario, el texto queda más reciente y al cargar lo regenera.
        if (!ReplaceFileWith(WithExtension(BasePath, AssetTextExtension), AsBytes(Text.View())) ||
            !ReplaceFileWith(WithExtension(BasePath, AssetExtension), WriteAssetBinary(Asset, HashAssetText(Text.View()))))
        {
            OutError = FormatText(FARO_TEXT("Assets", "AssetNoSeEscribe", "no se puede escribir en {}. Comprueba el espacio y los permisos."),
                                       FString::FromWide(BasePath.parent_path().wstring()));
            return false;
        }
        return true;
    }

    bool LoadAsset(const std::filesystem::path& BasePath, FAsset& Out, FString& OutError)
    {
        FAssetHeader Header;
        std::optional<FAsset> Loaded;
        if (!Synchronize(BasePath, Header, Loaded, OutError))
        {
            return false;
        }
        if (Loaded.has_value())
        {
            Out = std::move(*Loaded);
            return true;
        }
        std::vector<uint8> Bytes;
        if (!ReadWholeFile(WithExtension(BasePath, AssetExtension), Bytes))
        {
            OutError = FARO_TEXT("Assets", "AssetNoSeLee", "el archivo no se puede leer.").ToString();
        }
        else if (ReadAssetBinary(Bytes, Out, OutError))
        {
            return true;
        }
        // Binario ilegible o con los datos dañados aunque la cabecera esté bien: se recupera del texto.
        FString TextError;
        if (!ReadWholeFile(WithExtension(BasePath, AssetTextExtension), Bytes))
        {
            return false;
        }
        const std::string_view Text(reinterpret_cast<const char*>(Bytes.data()), Bytes.size());
        if (!ReadAssetText(Text, Out, TextError))
        {
            return false;
        }
        FARO_LOG(LogAssets, Warning, "{}.fasset estaba dañado y se ha recuperado de su texto equivalente.",
                 FString::FromWide(BasePath.wstring()));
        ReplaceFileWith(WithExtension(BasePath, AssetExtension), WriteAssetBinary(Out, HashAssetText(Text)));
        return true;
    }

    bool LoadAssetHeader(const std::filesystem::path& BasePath, FAssetHeader& Out, FString& OutError)
    {
        std::optional<FAsset> Loaded;
        return Synchronize(BasePath, Out, Loaded, OutError);
    }
}
