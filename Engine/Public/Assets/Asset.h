// Asset.h — un asset y sus dos representaciones en disco: .fasset (binario) y .fasset.json (texto).
//
// Por qué dos archivos:
//   - Nombre.fasset       lo que carga el motor: rápido y compacto. No se versiona (.gitignore).
//   - Nombre.fasset.json  equivalente sin pérdida, para el control de versiones: se compara línea a
//                         línea, se fusiona y se lee con un lector de pantalla. Los datos (vértices,
//                         píxeles, sonido) van en base64 al final, en líneas de ancho fijo.
// Guardar escribe los dos. El .fasset recuerda el hash del texto del que es equivalente: si al cargar
// el texto ha cambiado (p. ej. tras un "git pull"), manda el texto y el binario se regenera. También
// se regenera cualquiera de los dos que falte.
//
// Binario (little-endian): "FAST", versión, tamaño de cabecera, cabecera, datos. La cabecera va
// delante para que el registro pueda leerla sin cargar los datos.
#pragma once

#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

#include "Containers/Array.h"
#include "CoreTypes.h"
#include "Guid.h"
#include "Log.h"
#include "String/FaroString.h"

FARO_DECLARE_ENGINE_LOG_CATEGORY(LogAssets);

namespace Faro
{
    // Los valores se guardan en disco: añadir al final, no reordenar.
    enum class EAssetType : uint8
    {
        Unknown,
        StaticMesh,
        Material,
        Texture,
        Sound,
        SoundCue,
        Graph,
        Widget, // una interfaz de juego (UI/WidgetAsset.h)
        AnimStateMachine, // qué animación suena y cuándo (Animation/AnimStateMachine.h)
        ParticleSystem, // un efecto (Effects/ParticleSystem.h)
        LevelSequence, // una cinemática (Cinematics/LevelSequence.h)
    };
    // El último: al añadir un tipo hay que ponerlo aquí.
    inline constexpr EAssetType LastAssetType = EAssetType::LevelSequence;

    // Nombre estable que se escribe en el JSON ("StaticMesh"). El nombre visible lo traduce el editor.
    [[nodiscard]] const char* GetAssetTypeName(EAssetType Type) noexcept;
    [[nodiscard]] EAssetType ParseAssetType(std::string_view Name) noexcept;

    // Opciones con las que se importó. Se guardan en el asset para reimportar igual. Cada tipo usa las suyas.
    struct FAssetImportSettings
    {
        float UnitScale = 100.0f;       // mallas: unidades del archivo → centímetros
        bool bRecomputeNormals = false; // mallas: ignorar las normales del archivo
        bool bImportMaterials = true;   // mallas: crear también sus materiales y texturas
        bool bGenerateMipmaps = true;   // texturas (también las que trae una malla)
        bool bForceMono = false;        // sonidos: mezclar a un canal (ahorra memoria si se sitúan en 3D)
        bool bStreamOgg = false;        // sonidos OGG: dejarlos comprimidos y decodificar al sonar (música)

        bool operator==(const FAssetImportSettings&) const = default;
    };

    // Archivo del que salió el asset. No se guarda la fecha: git la cambia al clonar y ensuciaría el JSON.
    struct FAssetSourceFile
    {
        FString Path; // virtual ("/Game/Origen/Casa.gltf") si está dentro de un montaje; si no, absoluta
        uint64 Hash = 0;

        bool operator==(const FAssetSourceFile&) const = default;
    };

    struct FAssetDependency
    {
        FGuid Id;
        // Última ruta conocida: solo para mensajes y para leer el JSON. Lo que vale es el GUID.
        FString LastKnownPath;

        bool operator==(const FAssetDependency&) const = default;
    };

    // Todo menos los datos: lo que el registro mantiene en memoria.
    struct FAssetHeader
    {
        FGuid Id;
        EAssetType Type = EAssetType::Unknown;
        // El primero es el archivo elegido; los demás, los que este lee (.bin de glTF, .mtl de OBJ).
        std::vector<FAssetSourceFile> Sources;
        // Pieza dentro del origen ("material:Madera"). Vacío = el asset principal del archivo.
        FString SubObject;
        FAssetImportSettings Settings;
        std::vector<FAssetDependency> Dependencies;

        bool operator==(const FAssetHeader&) const = default;
    };

    struct FAsset
    {
        FAssetHeader Header;
        std::vector<uint8> Payload; // ver AssetPayloads.h

        bool operator==(const FAsset&) const = default;
    };

    inline constexpr std::string_view AssetExtension = ".fasset";
    inline constexpr std::string_view AssetTextExtension = ".fasset.json";

    // FNV-1a de 64 bits: detecta cambios, no protege contra manipulaciones.
    [[nodiscard]] uint64 HashBytes(std::span<const uint8> Data) noexcept;
    bool HashFile(const std::filesystem::path& Path, uint64& OutHash);

    // --- Conversión en memoria ---------------------------------------------------------------
    // TextHash = hash del JSON equivalente (0 = desconocido).
    [[nodiscard]] std::vector<uint8> WriteAssetBinary(const FAsset& Asset, uint64 TextHash = 0);
    bool ReadAssetBinary(std::span<const uint8> Data, FAsset& Out, FString& OutError, uint64* OutTextHash = nullptr);
    [[nodiscard]] FString WriteAssetText(const FAsset& Asset);
    bool ReadAssetText(std::string_view Text, FAsset& Out, FString& OutError);
    // Hash del texto sin los retornos de carro: git puede cambiar LF por CRLF y sigue siendo el mismo.
    [[nodiscard]] uint64 HashAssetText(std::string_view Text) noexcept;

    // --- Disco -------------------------------------------------------------------------------
    // BasePath = ruta real sin extensión (Content/Game/Casa). Cada archivo se escribe aparte y se
    // renombra al final: un fallo a medias no deja un asset truncado.
    bool SaveAsset(const std::filesystem::path& BasePath, const FAsset& Asset, FString& OutError);
    // Pone al día los dos archivos si hace falta y carga el asset completo.
    bool LoadAsset(const std::filesystem::path& BasePath, FAsset& Out, FString& OutError);
    // Igual, pero solo la cabecera: no lee los datos si el binario está al día.
    bool LoadAssetHeader(const std::filesystem::path& BasePath, FAssetHeader& Out, FString& OutError);
}
