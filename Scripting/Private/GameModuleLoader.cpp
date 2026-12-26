// GameModuleLoader.cpp — ver GameModuleLoader.h.
#include "GameModuleLoader.h"

#include <windows.h>

#include <psapi.h>

#include <format>
#include <string_view>

#include "GameModule.h"
#include "Object/GarbageCollector.h"
#include "Object/Object.h"
#include "String/Text.h"

namespace Faro::Scripting
{
    namespace
    {
        void SetError(FString* OutError, const FString& Error)
        {
            if (OutError != nullptr)
            {
                *OutError = Error;
            }
        }

        // Las copias de sesiones anteriores. Las que use otro editor abierto no se dejan borrar.
        void DeleteOldCopies(const std::filesystem::path& Folder, const std::wstring& Stem)
        {
            std::error_code Problem;
            for (const std::filesystem::directory_entry& Entry : std::filesystem::directory_iterator(Folder, Problem))
            {
                if (Entry.path().extension() == L".dll" && Entry.path().filename().wstring().starts_with(Stem + L"-"))
                {
                    std::error_code Ignored;
                    std::filesystem::remove(Entry.path(), Ignored);
                }
            }
        }
    }

    FGameModule::~FGameModule()
    {
        // Si aún quedan objetos, la DLL se queda cargada: el programa está terminando de todos modos.
        FString Error;
        if (IsLoaded() && !Unload(&Error))
        {
            FARO_LOG(LogObject, Warning, "{}", Error);
        }
    }

    bool FGameModule::Load(const std::filesystem::path& Dll, FString* OutError)
    {
        static uint32 LoadCount = 0;
        const std::filesystem::path Folder = Dll.parent_path() / L"Cargados";
        const std::wstring Stem = Dll.stem().wstring();
        if (LoadCount == 0)
        {
            DeleteOldCopies(Folder, Stem);
        }
        std::error_code Problem;
        std::filesystem::create_directories(Folder, Problem);
        const std::filesystem::path NewCopy = Folder / std::format(L"{}-{}-{}.dll", Stem, GetCurrentProcessId(), ++LoadCount);
        if (!std::filesystem::copy_file(Dll, NewCopy, std::filesystem::copy_options::overwrite_existing, Problem))
        {
            SetError(OutError, FormatText(FARO_TEXT("Scripting", "CopiaFallo", "No se ha podido copiar {} para cargarla."),
                                          FString::FromWide(Dll.filename().wstring())));
            return false;
        }
        return LoadCopy(NewCopy, OutError);
    }

    bool FGameModule::LoadCopy(const std::filesystem::path& LoadedCopy, FString* OutError)
    {
        if (IsLoaded())
        {
            SetError(OutError, FARO_TEXT("Scripting", "YaCargado", "Ya hay un módulo de juego cargado.").ToString());
            return false;
        }
        const HMODULE Module = LoadLibraryExW(LoadedCopy.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (Module == nullptr)
        {
            SetError(OutError, FormatText(FARO_TEXT("Scripting", "CargaFallo", "Windows no ha podido cargar el módulo de juego (error {})."),
                                          static_cast<uint32>(GetLastError())));
            return false;
        }
        using FInfoFunction = const char* (*)();
        // El paso intermedio por void* evita el aviso de conversión entre tipos de función (C4191).
        const auto Info = reinterpret_cast<FInfoFunction>(reinterpret_cast<void*>(GetProcAddress(Module, "FaroGameModuleInfo")));
        MODULEINFO Image = {};
        if (Info == nullptr || std::string_view(Info()) != FARO_GAME_MODULE_INFO ||
            !GetModuleInformation(GetCurrentProcess(), Module, &Image, sizeof(Image)))
        {
            FreeLibrary(Module);
            SetError(OutError, FARO_TEXT("Scripting", "NoCompatible",
                                         "El módulo de juego no es de esta versión del editor. Vuelve a compilarlo; si lo has "
                                         "escrito a mano, comprueba que un .cpp tiene FARO_IMPLEMENT_GAME_MODULE().")
                                   .ToString());
            return false;
        }
        Handle = Module;
        ImageSize = Image.SizeOfImage;
        Copy = LoadedCopy;
        return true;
    }

    bool FGameModule::Unload(FString* OutError)
    {
        if (!IsLoaded())
        {
            return true;
        }
        int32 Alive = 0;
        FString First;
        for (const UObject* Object : FUObjectArray::Get().GetLiveObjects())
        {
            if (Object != nullptr && Owns(*Object) && Alive++ == 0)
            {
                First = Object->GetPathName();
            }
        }
        if (Alive > 0)
        {
            SetError(OutError, FormatText(FARO_TEXT("Scripting", "ObjetosVivos",
                                                    "No se puede descargar el módulo de juego: siguen en uso {} objetos suyos, como {}."),
                                          Alive, First));
            return false;
        }
        FreeLibrary(static_cast<HMODULE>(Handle));
        Handle = nullptr;
        ImageSize = 0;
        return true;
    }

    TArray<const UClass*> FGameModule::GetClasses() const
    {
        TArray<const UClass*> Classes = FReflectionRegistry::GetAllClasses();
        std::erase_if(Classes, [this](const UClass* Class) { return !Contains(Class); });
        return Classes;
    }

    bool FGameModule::Contains(const void* Address) const noexcept
    {
        const auto* const Begin = static_cast<const uint8*>(Handle);
        const auto* const Byte = static_cast<const uint8*>(Address);
        return Handle != nullptr && Byte >= Begin && Byte < Begin + ImageSize;
    }

    bool FGameModule::Owns(const UObject& Object) const noexcept
    {
        // Lo primero de un objeto con funciones virtuales es la dirección de su tabla. Un componente del
        // motor creado con CreateDefaultSubobject<T> en el juego usa la copia de la tabla que el
        // compilador puso en la DLL, aunque su clase sea del editor.
        const void* const VirtualTable = *reinterpret_cast<const void* const*>(&Object);
        return Contains(VirtualTable) || Contains(&Object.GetClass());
    }
}
