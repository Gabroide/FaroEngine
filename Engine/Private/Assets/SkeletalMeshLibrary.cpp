// SkeletalMeshLibrary.cpp — ver SkeletalMeshLibrary.h.
#include "Assets/SkeletalMeshLibrary.h"

#include "Paths.h"

namespace Faro
{
    FSkeletalMeshLibrary& FSkeletalMeshLibrary::Get()
    {
        static FSkeletalMeshLibrary Instance;
        return Instance;
    }

    std::shared_ptr<const Renderer::FSkeletalMeshData> FSkeletalMeshLibrary::Load(const FString& Path, FString& OutError)
    {
        const std::string Key = Path.ToStdString();
        if (const auto Found = Entries.find(Key); Found != Entries.end())
        {
            return Found->second;
        }
        constexpr std::string_view EnginePrefix = "/Engine/";
        std::string_view Relative = Path.View();
        if (Relative.starts_with(EnginePrefix))
        {
            Relative.remove_prefix(EnginePrefix.size());
        }
        // Con una ruta absoluta, el operador / se queda solo con ella.
        const std::filesystem::path File = FPaths::FindEngineContentDir() / FString(Relative).ToWide();
        auto Data = std::make_shared<Renderer::FSkeletalMeshData>();
        if (!Renderer::ImportSkeletalGltf(File, *Data, OutError))
        {
            return nullptr; // no se recuerda: se puede arreglar el archivo y volver a intentarlo
        }
        return Entries[Key] = std::move(Data);
    }

    void FSkeletalMeshLibrary::AddGenerated(const FString& Path, Renderer::FSkeletalMeshData Data)
    {
        Entries[Path.ToStdString()] = std::make_shared<const Renderer::FSkeletalMeshData>(std::move(Data));
    }
}
