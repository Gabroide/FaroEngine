// SaveGame.cpp — ver SaveGame.h.
#include "SaveGame/SaveGame.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <optional>

#include "FileSystem/VirtualFileSystem.h"
#include "Json/Json.h"
#include "Log.h"
#include "Reflection/Registry.h"
#include "Serialization/JsonSerializer.h"
#include "String/Text.h"

FARO_DEFINE_LOG_CATEGORY(LogSaveGame, Log);

namespace Faro
{
    FARO_IMPLEMENT_CLASS(USaveGame);

    namespace
    {
        constexpr const char* FormatName = "FaroPartida";
        // Sube solo si un archivo viejo deja de poder leerse tal cual.
        constexpr int32 FormatVersion = 1;

        FString GetSlotPath(std::string_view Slot, const char* Extension = "json") { return FString::Printf("{}/{}.{}", SaveGameFolder, Slot, Extension); }

        FString DescribeDamaged() { return FARO_TEXT("Partida", "Danada", "La partida guardada está dañada y no se puede leer.").ToString(); }
    }

    bool IsValidSaveSlot(std::string_view Slot)
    {
        return !Slot.empty() && Slot.size() <= 64 &&
               std::ranges::all_of(Slot, [](char C) { return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == '-' || C == '_'; });
    }

    bool DoesSaveGameExist(std::string_view Slot) { return IsValidSaveSlot(Slot) && FVirtualFileSystem::Get().Exists(GetSlotPath(Slot).View()); }

    bool SaveGameToSlot(const USaveGame& Save, std::string_view Slot, FString& OutError)
    {
        const FVirtualFileSystem& Files = FVirtualFileSystem::Get();
        const FString Path = GetSlotPath(Slot);
        const FString Temporary = GetSlotPath(Slot, "tmp");
        const std::optional<std::filesystem::path> Target = IsValidSaveSlot(Slot) ? Files.Resolve(Path.View()) : std::nullopt;
        const std::optional<std::filesystem::path> Source = Target.has_value() ? Files.Resolve(Temporary.View()) : std::nullopt;
        if (!Source.has_value())
        {
            FARO_LOG(LogSaveGame, Error, "No se puede guardar en la ranura {}: su nombre no vale o no hay carpeta de partidas.", Slot);
            OutError = FARO_TEXT("Partida", "SinCarpeta", "No hay dónde guardar la partida.").ToString();
            return false;
        }
        FJsonValue Root = FJsonValue::MakeObject();
        Root.Add("Format", FJsonValue::MakeString(FString(FormatName)));
        Root.Add("Version", FJsonValue::MakeNumber(FormatVersion));
        Root.Add("Class", FJsonValue::MakeString(Save.GetClass().GetName().ToString()));
        Root.Add("Data", FJsonSerializer::StructToJson(Save.GetClass(), dynamic_cast<const void*>(&Save), false));
        // MOVEFILE_WRITE_THROUGH: no se da por guardada hasta que el cambio está en el disco.
        if (!Files.WriteTextFile(Temporary.View(), Root.ToString(true).View()) ||
            MoveFileExW(Source->c_str(), Target->c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE)
        {
            FARO_LOG(LogSaveGame, Error, "No se ha podido escribir {} (error de Windows {}).", Path, GetLastError());
            DeleteFileW(Source->c_str());
            OutError = FARO_TEXT("Partida", "NoSeEscribe", "No se ha podido escribir en el disco. Mira si está lleno o protegido.").ToString();
            return false;
        }
        return true;
    }

    USaveGame* LoadGameFromSlot(std::string_view Slot, const UClass& ExpectedClass, FString& OutError)
    {
        if (!DoesSaveGameExist(Slot))
        {
            OutError = FARO_TEXT("Partida", "NoHay", "No hay ninguna partida guardada.").ToString();
            return nullptr;
        }
        const FString Path = GetSlotPath(Slot);
        FString Text;
        FJsonValue Root;
        FString Detail;
        if (!FVirtualFileSystem::Get().ReadTextFile(Path.View(), Text) || !FJsonValue::Parse(Text.View(), Root, &Detail) || !Root.IsObject())
        {
            FARO_LOG(LogSaveGame, Error, "{} no se puede leer: {}", Path, Detail);
            OutError = DescribeDamaged();
            return nullptr;
        }
        const FJsonValue* const Format = Root.Find("Format");
        const FJsonValue* const Version = Root.Find("Version");
        const FJsonValue* const ClassName = Root.Find("Class");
        const FJsonValue* const Data = Root.Find("Data");
        if (Format == nullptr || !Format->IsString() || Format->AsString() != FormatName || Version == nullptr || Version->GetType() != EJsonType::Number || ClassName == nullptr ||
            !ClassName->IsString() || Data == nullptr || !Data->IsObject())
        {
            FARO_LOG(LogSaveGame, Error, "{} no es una partida guardada.", Path);
            OutError = DescribeDamaged();
            return nullptr;
        }
        if (Version->AsNumber() > FormatVersion)
        {
            OutError = FARO_TEXT("Partida", "Nueva", "La partida es de una versión más nueva del juego.").ToString();
            return nullptr;
        }
        // La clase la dice el archivo, y el archivo lo puede cambiar cualquiera: solo se crea si es de las que se esperan.
        const UClass* const Class = FReflectionRegistry::FindClass(FName(ClassName->AsString()));
        if (Class == nullptr || !Class->IsChildOf(ExpectedClass) || !Class->CanConstruct())
        {
            FARO_LOG(LogSaveGame, Error, "{} es de la clase {}, y se esperaba {}.", Path, ClassName->AsString(), ExpectedClass.GetName());
            OutError = FARO_TEXT("Partida", "OtraClase", "La partida guardada es de otro juego.").ToString();
            return nullptr;
        }
        auto* const Save = Cast<USaveGame>(NewObject(*Class));
        if (Save == nullptr || !FJsonSerializer::JsonToStruct(*Data, *Class, dynamic_cast<void*>(Save), &Detail))
        {
            FARO_LOG(LogSaveGame, Error, "{} tiene datos que no valen: {}", Path, Detail);
            OutError = DescribeDamaged();
            return nullptr;
        }
        return Save;
    }

    bool DeleteSaveGame(std::string_view Slot)
    {
        const std::optional<std::filesystem::path> Path = IsValidSaveSlot(Slot) ? FVirtualFileSystem::Get().Resolve(GetSlotPath(Slot).View()) : std::nullopt;
        std::error_code Error;
        return Path.has_value() && std::filesystem::remove(*Path, Error);
    }
}
