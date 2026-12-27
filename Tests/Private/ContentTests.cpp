// ContentTests.cpp — modelo del Content Browser (etapa 08B): árbol, búsqueda, filtros, colecciones y
// referencias, sin ventanas y con assets de mentira en una carpeta temporal.
#include <windows.h>

#include <filesystem>

#include "Assets/AssetRegistry.h"
#include "Content/ContentModel.h"
#include "GameFramework/Actor.h"
#include "Serialization/Serialization.h"
#include "String/TextLocalization.h"
#include "Sound/SoundEdit.h"
#include "TestFramework.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    struct FContentFixture
    {
        std::filesystem::path Root;
        FVirtualFileSystem Files;
        FAssetRegistry Registry{Files};
        FContentCollections Collections;
        FGuid Texture;
        FGuid Material;
        FGuid House;
        FGuid Tree;

        explicit FContentFixture(const wchar_t* Name)
            : Root(std::filesystem::temp_directory_path() / (L"FaroContent_" + std::to_wstring(GetCurrentProcessId()) + L"_" + Name))
        {
            FTextLocalization::SetCurrentCulture("es");
            std::filesystem::remove_all(Root);
            std::filesystem::create_directories(Root / L"Vacía");
            Files.Mount("/Game", Root);
            Files.Mount("/Saved", Root / L"NoExiste"); // no debe salir en el Content Browser
            Texture = Add("/Game/Casas/Ladrillo", EAssetType::Texture, {});
            Material = Add("/Game/Casas/Pared", EAssetType::Material, {Texture});
            House = Add("/Game/Casas/Casa", EAssetType::StaticMesh, {Material});
            Tree = Add("/Game/Árbol", EAssetType::StaticMesh, {});
        }
        ~FContentFixture()
        {
            std::error_code Error;
            std::filesystem::remove_all(Root, Error);
        }

        FGuid Add(const char* Path, EAssetType Type, const std::vector<FGuid>& Uses)
        {
            FAsset Asset;
            Asset.Header.Id = FGuid::NewGuid();
            Asset.Header.Type = Type;
            Asset.Payload = {1, 2, 3};
            for (const FGuid& Use : Uses)
            {
                Asset.Header.Dependencies.push_back({Use, Registry.Find(Use)->Path});
            }
            FString Error;
            if (!Registry.Save(Path, Asset, Error))
            {
                Tests::ReportFailure(__FILE__, __LINE__, Error.ToStdString());
            }
            return Asset.Header.Id;
        }
        void Remove(const FGuid& Id)
        {
            FString Error;
            const bool bDeleted = Registry.DeleteAsset(
                Id,
                [](const std::vector<std::filesystem::path>& Paths)
                {
                    for (const std::filesystem::path& Path : Paths)
                    {
                        std::filesystem::remove(Path);
                    }
                    return true;
                },
                Error);
            FARO_EXPECT(bDeleted);
        }
        // Nombres de la lista, separados por comas.
        [[nodiscard]] std::string List(const FContentFilter& Filter) const
        {
            std::vector<FString> Names;
            for (const FContentItem& Item : BuildContentItems(Registry, Collections, Filter))
            {
                Names.push_back(Item.Name);
            }
            return FString::Join(Names, ",").ToStdString();
        }
    };

    [[nodiscard]] FContentPlace Folder(const char* Path) { return {EContentPlace::Folder, Path}; }
}

FARO_TEST(Content, ArbolYLista)
{
    FContentFixture F(L"Lista");
    F.Collections.Add("Favoritos", {F.House});
    std::string Tree;
    for (const FContentTreeNode& Node : BuildContentTree(F.Registry, F.Collections))
    {
        Tree += std::string(static_cast<size_t>(Node.Depth), '.') + Node.Text.ToStdString() + "\n";
    }
    FARO_EXPECT(Tree == "Juego (/Game)\n.Casas\n.Vacía\nColecciones\n.Favoritos\n");

    // Carpetas antes que assets; sin búsqueda, solo lo de la propia carpeta.
    FARO_EXPECT(F.List({Folder("/Game"), "", EAssetType::Unknown}) == "Casas,Vacía,Árbol");
    FARO_EXPECT(F.List({Folder("/Game/Casas"), "", EAssetType::Unknown}) == "Casa,Ladrillo,Pared");
    FARO_EXPECT(F.List({Folder("/Game/Casas"), "", EAssetType::Texture}) == "Ladrillo");
    // Buscar entra en las subcarpetas, sin tildes ni mayúsculas y con las palabras en cualquier orden.
    FARO_EXPECT(F.List({Folder("/Game"), "ARBOL", EAssetType::Unknown}) == "Árbol");
    FARO_EXPECT(F.List({Folder("/Game"), "llo ladr", EAssetType::Unknown}) == "Ladrillo");
    FARO_EXPECT(F.List({Folder("/Game"), "a", EAssetType::StaticMesh}) == "Árbol,Casa");
    FARO_EXPECT(F.List({Folder("/Game/Vacía"), "casa", EAssetType::Unknown}).empty());
    // Un archivo suelto se ve, pero no como asset.
    FARO_EXPECT(F.Files.WriteTextFile("/Game/Vacía/notas.txt", "hola"));
    const TArray<FContentItem> Loose = BuildContentItems(F.Registry, F.Collections, {Folder("/Game/Vacía"), "", EAssetType::Unknown});
    FARO_EXPECT(Loose.size() == 1 && Loose[0].Kind == EContentItem::File && Loose[0].TypeText == "Archivo TXT");
    FARO_EXPECT(MakeFreeFolderName(F.Registry, "/Game") == "Carpeta nueva");
}

FARO_TEST(Content, Colecciones)
{
    FContentFixture F(L"Colecciones");
    FARO_EXPECT(F.Collections.Add("Pueblo", {F.House, F.Tree}) == 2);
    FARO_EXPECT(F.Collections.Add("pueblo", {F.House}) == 0 && F.Collections.Items.size() == 1);
    const FContentFilter Filter{{EContentPlace::Collection, "Pueblo"}, "", EAssetType::Unknown};
    FARO_EXPECT(F.List(Filter) == "Árbol,Casa");

    // Renombrar un asset no lo saca de la colección; guardarla y leerla, tampoco.
    FString Error;
    FARO_EXPECT(F.Registry.MoveAsset(F.House, "/Game/Vacía/Mansión", Error));
    const FString Json = FJsonSerializer::ToString(F.Collections);
    F.Collections = {};
    FARO_EXPECT(FJsonSerializer::FromString(Json.View(), F.Collections, &Error));
    FARO_EXPECT(F.List(Filter) == "Árbol,Mansión");

    FARO_EXPECT(F.Collections.Remove("Pueblo", {F.Tree}) == 1);
    F.Remove(F.House); // un asset borrado deja de salir sin estropear la colección
    FARO_EXPECT(F.List(Filter).empty());
    F.Collections.Add("Otra", {F.Tree});
    FARO_EXPECT(!F.Collections.Rename("Pueblo", "otra") && F.Collections.Rename("Pueblo", "PUEBLO") && F.Collections.Delete("Otra"));
    FARO_EXPECT(F.Collections.Delete("PUEBLO") && F.Collections.Items.empty() && !F.Collections.Delete("Pueblo"));
}

FARO_TEST(Content, Referencias)
{
    FContentFixture F(L"Referencias");
    FEditorWorld World;
    FARO_EXPECT(World.Initialize(300.0f, 1));
    AActor* const Actor = World.SpawnMeshActor(FVector3::Zero, "/Game/Casas/Casa.fasset", "Casa");
    FARO_EXPECT(Actor != nullptr && Actor->GetActorLabel() == "Casa_1");
    const TArray<AActor*> Actors = World.GetAllActors();
    FARO_EXPECT(FindActorsUsingAsset(Actors, F.Registry, F.House) == TArray<AActor*>{Actor});

    const FString Text = DescribeAssetReferences(F.Registry, Actors, F.House);
    FARO_EXPECT(Text.Contains("Lo usan (1):") && Text.Contains("Actor del nivel: Casa_1") && Text.Contains("Material: /Game/Casas/Pared"));
    FARO_EXPECT(DescribeUsesOf(F.Registry, Actors, {F.House}) == TArray<FString>{"El actor Casa_1 del nivel usa Casa."});
    FARO_EXPECT(DescribeUsesOf(F.Registry, Actors, {F.Texture}) == TArray<FString>{"El material Pared usa Ladrillo."});
    // Borrar juntos el material y su textura no rompe nada entre ellos: solo queda la malla.
    FARO_EXPECT(DescribeUsesOf(F.Registry, Actors, {F.Material, F.Texture}) == TArray<FString>{"La malla Casa usa Pared."});
    FARO_EXPECT(DescribeUsesOf(F.Registry, Actors, {F.Tree}).empty());

    FContentItem Houses;
    Houses.Kind = EContentItem::Folder;
    Houses.Path = "/Game/Casas";
    FARO_EXPECT(GatherAssets(F.Registry, {Houses}).size() == 3);

    // Al renombrar la malla, el actor la sigue; y una copia del actor usa la misma malla.
    FString Error;
    FARO_EXPECT(F.Registry.MoveFolder("/Game/Casas", "/Game/Pueblo", Error));
    FARO_EXPECT(RefreshActorMeshPaths(Actors, F.Registry) == 1 && RefreshActorMeshPaths(Actors, F.Registry) == 0);
    // Lo mismo con los sonidos (10): cuentan como uso y siguen al asset.
    UAudioComponent* const Sound = AddAudio(*Actor, false, "/Game/Pueblo/Pared.fasset");
    FARO_EXPECT(FindActorsUsingAsset(Actors, F.Registry, F.Material) == TArray<AActor*>{Actor});
    FARO_EXPECT(F.Registry.MoveAsset(F.Material, "/Game/Pueblo/Muro", Error) && RefreshActorMeshPaths(Actors, F.Registry) == 1);
    FARO_EXPECT(Sound->SoundPath == "/Game/Pueblo/Muro.fasset");
    FARO_EXPECT(F.Registry.MoveAsset(F.Material, "/Game/Pueblo/Pared", Error) && RemoveAudio(*Actor) == 1);
    // Al elegir un asset para una propiedad solo salen los de su tipo.
    const auto Accept = MakeAssetTypeFilter(&F.Registry, "Material;Texture");
    FARO_EXPECT(Accept("/Game/Pueblo/Pared.fasset") && !Accept("/Game/Pueblo/Casa.fasset") && Accept("/Engine/Meshes/Muestra.gltf"));
    FARO_EXPECT(FEditorWorld::GetMeshPath(*Actor) == "/Game/Pueblo/Casa.fasset");
    const TArray<AActor*> Copies = World.DuplicateActors({Actor}, {10.0f, 0.0f, 0.0f});
    FARO_EXPECT(Copies.size() == 1 && Copies[0]->GetActorLabel() == "Casa_2" && FEditorWorld::GetMeshPath(*Copies[0]) == "/Game/Pueblo/Casa.fasset");
    // Con nombre propio, la copia se llama como el original y no como su malla (14A).
    Copies[0]->ActorLabel = FString("pared");
    const TArray<AActor*> Named = World.DuplicateActors({Copies[0]}, {10.0f, 0.0f, 0.0f});
    FARO_EXPECT(Named.size() == 1 && Named[0]->GetActorLabel() == "pared_1");
    FARO_EXPECT(World.DestroyActors(Named) == 1);

    // Una referencia rota se lee en la propia lista.
    F.Remove(F.Material);
    const TArray<FContentItem> Items = BuildContentItems(F.Registry, F.Collections, {Folder("/Game/Pueblo"), "casa", EAssetType::Unknown});
    FARO_EXPECT(Items.size() == 1 && Items[0].Problem == "Casa usa el material Pared, que ya no existe.");
    FARO_EXPECT(DescribeAssetReferences(F.Registry, Actors, F.House).Contains("Falta: /Game/Pueblo/Pared, que ya no existe."));
}
