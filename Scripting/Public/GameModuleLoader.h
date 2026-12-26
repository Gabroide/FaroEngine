// GameModuleLoader.h — carga y descarga la DLL de un juego (etapa 11A).
//
// Windows bloquea el archivo de una DLL cargada, y MSBuild no podría volver a escribirlo. Por eso se
// carga una COPIA con un número distinto cada vez, en la carpeta Cargados junto a la original.
//
// Las clases del juego se registran solas al cargar (FARO_IMPLEMENT_CLASS) y se quitan al descargar
// (~UStruct). Antes de descargar no puede quedar vivo ningún objeto suyo: su tabla virtual está
// dentro de la DLL y la próxima llamada saltaría a memoria que ya no existe. Unload lo comprueba.
#pragma once

#include <filesystem>

#include "Containers/Array.h"
#include "String/FaroString.h"

namespace Faro
{
    class UClass;
    class UObject;
}

namespace Faro::Scripting
{
    class FGameModule
    {
    public:
        FGameModule() = default;
        ~FGameModule();
        FGameModule(const FGameModule&) = delete;
        FGameModule& operator=(const FGameModule&) = delete;

        // Dll es la que genera MSBuild; se copia antes de cargarla. Falla si ya hay una cargada.
        bool Load(const std::filesystem::path& Dll, FString* OutError = nullptr);
        // Falso, sin descargar nada, si queda algún objeto vivo del módulo.
        bool Unload(FString* OutError = nullptr);
        [[nodiscard]] bool IsLoaded() const noexcept { return Handle != nullptr; }
        // La copia cargada: sirve para volver a cargar esta misma versión con LoadCopy.
        [[nodiscard]] const std::filesystem::path& GetLoadedCopy() const noexcept { return Copy; }
        bool LoadCopy(const std::filesystem::path& LoadedCopy, FString* OutError = nullptr);

        // Clases que define el módulo, por orden alfabético.
        [[nodiscard]] TArray<const UClass*> GetClasses() const;
        // ¿Está Address (una clase, una tabla virtual…) dentro de la DLL?
        [[nodiscard]] bool Contains(const void* Address) const noexcept;
        // ¿Depende el objeto de la DLL? Por su clase o porque lo construyó código del juego.
        [[nodiscard]] bool Owns(const UObject& Object) const noexcept;

    private:
        void* Handle = nullptr;
        size_t ImageSize = 0;
        std::filesystem::path Copy;
    };
}
