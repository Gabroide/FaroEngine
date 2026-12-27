// AnimationTests.cpp — pruebas de la etapa 13A: esqueletos, clips, mezcla, retarget, importación de glTF con
// piel, componente y dibujo con WARP.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#include "Assets/SkeletalMeshLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/World.h"
#include "GameFramework/WorldRenderScene.h"
#include "MeshScene.h"
#include "Object/GarbageCollector.h"
#include "Paths.h"
#include "RenderDevice.h"
#include "ShaderLibrary.h"
#include "SkeletalMesh.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Renderer;

namespace
{
    [[nodiscard]] std::filesystem::path MeshFile(const wchar_t* Name) { return FPaths::FindEngineContentDir() / L"Meshes" / Name; }

    [[nodiscard]] FQuat Turn(const FVector3& Axis, float Degrees) { return FQuat(Axis, FMath::DegreesToRadians(Degrees)); }

    // Dos huesos en vertical: Raiz en el origen y Punta a 100 cm.
    [[nodiscard]] FSkeleton MakeSkeleton()
    {
        FSkeleton Skeleton;
        Skeleton.Bones.push_back({"Raiz", -1, FTransform::Identity});
        Skeleton.Bones.push_back({"Punta", 0, FTransform(FVector3(0, 0, 100))});
        return Skeleton;
    }

    [[nodiscard]] FAnimationClip MakeTurnClip(int32 Bone, float Degrees)
    {
        FAnimationClip Clip;
        Clip.Name = "Giro";
        Clip.Duration = 2.0f;
        FBoneTrack Track;
        Track.Bone = Bone;
        Track.Rotation.Times = {0.0f, 2.0f};
        Track.Rotation.Values = {FQuat::Identity, Turn(FVector3::Right, Degrees)};
        Clip.Tracks.push_back(Track);
        return Clip;
    }

    [[nodiscard]] FVector3 BonePosition(const FSkeletalMeshData& Data, const FSkeletonPose& Pose, std::string_view Bone)
    {
        const int32 Index = Data.Skeleton.FindBone(Bone);
        return Index >= 0 ? Data.Skeleton.ComputeGlobalMatrices(Pose)[static_cast<size_t>(Index)].GetOrigin() : FVector3(1e9f);
    }

    [[nodiscard]] FSkeletonPose PoseAt(const FSkeletalMeshData& Data, const FAnimationClip& Clip, float Time)
    {
        FSkeletonPose Pose = Data.Skeleton.GetRestPose();
        Clip.Sample(Time, true, Pose);
        return Pose;
    }

    [[nodiscard]] FSkeletalMeshData LoadCharacter(const wchar_t* Name)
    {
        FSkeletalMeshData Data;
        FString Error;
        FARO_EXPECT(ImportSkeletalGltf(MeshFile(Name), Data, Error));
        FARO_EXPECT(Error.IsEmpty());
        return Data;
    }

    // Un triángulo pegado a un hueso, con un giro cúbico y una traslación a saltos. Los datos van en floats.
    // Joint, Time1 y WeightCount permiten estropearlo.
    [[nodiscard]] std::filesystem::path WriteTriangle(const wchar_t* Name, uint32 Joint, float Time1, const char* Weights = R"(,"WEIGHTS_0":2)")
    {
        const std::filesystem::path Dir = std::filesystem::temp_directory_path() / L"FaroAnimacion";
        std::error_code Ignored;
        std::filesystem::create_directories(Dir, Ignored);
        const float Half = std::sqrt(0.5f); // 90 grados
        const float Floats[] = {
            0, 0, 0, 1, 0, 0, 0, 1, 0,                      // 0: posiciones
            2, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0,             // 36: pesos sin normalizar
            0, Time1,                                       // 84: tiempos
            0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0,             // 92: giro 0 (tangente, valor, tangente)
            0, 0, 0, 0, 0, Half, 0, Half, 0, 0, 0, 0,       // 140: giro 1, alrededor de +Y
            0, 0, 0, 0, 0, 1,                               // 188: traslaciones
        };
        const uint8 J = static_cast<uint8>(Joint);
        const uint8 Joints[12] = {J, 0, 0, 0, J, 0, 0, 0, J, 0, 0, 0}; // 212
        std::ofstream Bin(Dir / (std::wstring(Name) + L".bin"), std::ios::binary);
        Bin.write(reinterpret_cast<const char*>(Floats), sizeof(Floats));
        Bin.write(reinterpret_cast<const char*>(Joints), sizeof(Joints));
        const std::string Stem = std::filesystem::path(Name).string();
        std::ofstream File(Dir / (std::wstring(Name) + L".gltf"), std::ios::binary);
        File << R"({"asset":{"version":"2.0"},"scenes":[{"nodes":[0,1]}],"nodes":[{"name":"Hueso"},{"mesh":0,"skin":0,"translation":[9,9,9]}],)"
             << R"("skins":[{"joints":[0]}],"buffers":[{"byteLength":224,"uri":")" << Stem << R"(.bin"}],"bufferViews":[)"
             << R"({"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":212,"byteLength":12},{"buffer":0,"byteOffset":36,"byteLength":48},)"
             << R"({"buffer":0,"byteOffset":84,"byteLength":8},{"buffer":0,"byteOffset":92,"byteLength":96},{"buffer":0,"byteOffset":188,"byteLength":24}],)"
             << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":1,"componentType":5121,"count":3,"type":"VEC4"},)"
             << R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC4"},{"bufferView":3,"componentType":5126,"count":2,"type":"SCALAR"},)"
             << R"({"bufferView":4,"componentType":5126,"count":6,"type":"VEC4"},{"bufferView":5,"componentType":5126,"count":2,"type":"VEC3"}],)"
             << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"JOINTS_0":1)" << Weights << R"(}}]}],)"
             << R"("animations":[{"name":"Prueba","samplers":[{"input":3,"output":4,"interpolation":"CUBICSPLINE"},{"input":3,"output":5,"interpolation":"STEP"}],)"
             << R"("channels":[{"sampler":0,"target":{"node":0,"path":"rotation"}},{"sampler":1,"target":{"node":0,"path":"translation"}}]}]})";
        return Dir / (std::wstring(Name) + L".gltf");
    }

    struct FAnimationWorld
    {
        UWorld* World = UWorld::CreateWorld("MundoAnimacion");
        USkeletalMeshComponent* Body = nullptr;
        FAnimationWorld()
        {
            World->BeginPlay();
            AActor* const Actor = World->SpawnActorDeferred<AActor>(FVector3::Zero);
            Body = Actor->CreateDefaultSubobject<USkeletalMeshComponent>("Cuerpo");
            Body->MeshPath = "Meshes/Personaje.gltf";
            Body->AnimationName = "Reposo";
            World->FinishSpawning(Actor);
        }
        ~FAnimationWorld()
        {
            USkeletalMeshComponent::SetReduceMotion(false);
            World->DestroyWorld();
            FGarbageCollector::Collect();
        }
    };
}

FARO_TEST(Animation, SampleInterpolatesLoopsAndClamps)
{
    const FSkeleton Skeleton = MakeSkeleton();
    FAnimationClip Clip = MakeTurnClip(0, 90.0f);
    FSkeletonPose Pose = Skeleton.GetRestPose();
    Clip.Sample(1.0f, false, Pose);
    FARO_EXPECT(Pose[0].Rotation.Equals(Turn(FVector3::Right, 45.0f), 1e-3f));
    FARO_EXPECT(Pose[1].Equals(Skeleton.Bones[1].LocalRest)); // sin pista: no se toca
    Clip.Sample(5.0f, true, Pose); // dos vueltas y media
    FARO_EXPECT(Pose[0].Rotation.Equals(Turn(FVector3::Right, 45.0f), 1e-3f));
    Clip.Sample(-0.5f, true, Pose); // hacia atrás también da la vuelta
    FARO_EXPECT(Pose[0].Rotation.Equals(Turn(FVector3::Right, 67.5f), 1e-3f));
    Clip.Sample(5.0f, false, Pose);
    FARO_EXPECT(Pose[0].Rotation.Equals(Turn(FVector3::Right, 90.0f), 1e-3f));
    Clip.Tracks[0].Rotation.bStep = true;
    Clip.Sample(1.9f, false, Pose);
    FARO_EXPECT(Pose[0].Rotation.Equals(FQuat::Identity, 1e-3f));
}

FARO_TEST(Animation, ValidateRejectsBadTracks)
{
    const FSkeleton Skeleton = MakeSkeleton();
    FString Error;
    FARO_EXPECT(MakeTurnClip(1, 10.0f).Validate(Skeleton, Error));
    FARO_EXPECT(!MakeTurnClip(2, 10.0f).Validate(Skeleton, Error));
    FAnimationClip Clip = MakeTurnClip(0, 10.0f);
    Clip.Tracks[0].Rotation.Times = {1.0f, 1.0f};
    FARO_EXPECT(!Clip.Validate(Skeleton, Error));
    FSkeleton Bad = Skeleton;
    Bad.Bones[0].Parent = 1;
    FARO_EXPECT(!Bad.Validate(Error));
}

FARO_TEST(Animation, BlendMovesBetweenPoses)
{
    const FSkeleton Skeleton = MakeSkeleton();
    const FSkeletonPose Rest = Skeleton.GetRestPose();
    FSkeletonPose Bent = Rest;
    Bent[0].Rotation = Turn(FVector3::Right, 90.0f);
    const FSkeletonPose Half = BlendPoses(Rest, Bent, 0.5f);
    const FVector3 Tip = Skeleton.ComputeGlobalMatrices(Half)[1].GetOrigin();
    // La punta va por el arco y no por la cuerda: el miembro conserva su largo.
    FARO_EXPECT_NEAR(Tip.Length(), 100.0f, 0.01f);
    FARO_EXPECT_NEAR(FMath::Abs(Tip.X), 70.71f, 0.05f);
    FARO_EXPECT_NEAR(Tip.Z, 70.71f, 0.05f);
    FARO_EXPECT(BlendPoses(Rest, Bent, 0.0f)[0].Rotation.Equals(Rest[0].Rotation));
    FARO_EXPECT(BlendPoses(Rest, Bent, 1.0f)[0].Rotation.Equals(Bent[0].Rotation));
}

FARO_TEST(Animation, BoneNamesIgnorePrefixAndSeparators)
{
    FARO_EXPECT(NormalizeBoneName("mixamorig:Left_Up-Leg.001") == "leftupleg001");
    FARO_EXPECT(NormalizeBoneName("Muslo Izq") == NormalizeBoneName("rig:muslo_izq"));
}

FARO_TEST(Animation, SampleCharacterImports)
{
    const FSkeletalMeshData Data = LoadCharacter(L"Personaje.gltf");
    FARO_EXPECT(Data.Skeleton.Bones.size() == 17);
    FARO_EXPECT(Data.Clips.size() == 3);
    FARO_EXPECT(Data.FindClip("Reposo") != nullptr && Data.FindClip("Andar") != nullptr && Data.FindClip("Correr") != nullptr);
    FARO_EXPECT_NEAR(Data.Mesh.BoundsMax.Z, 180.0f, 1.0f);
    FARO_EXPECT_NEAR(Data.Mesh.BoundsMin.Z, 0.0f, 0.5f);
    // En reposo cada matriz de la paleta es la identidad: la malla queda como se modeló.
    bool bIdentity = true;
    for (const FMatrix44& Matrix : Data.ComputeSkinMatrices(Data.Skeleton.GetRestPose()))
    {
        bIdentity = bIdentity && Matrix.Equals(FMatrix44::Identity, 1e-2f);
    }
    FARO_EXPECT(bIdentity);
    // La izquierda del personaje es -Y (mira a +X y la derecha es +Y).
    const FSkeletonPose Rest = Data.Skeleton.GetRestPose();
    FARO_EXPECT(BonePosition(Data, Rest, "Pie_Izq").Y < -5.0f);
    FARO_EXPECT(BonePosition(Data, Rest, "Pie_Der").Y > 5.0f);
    if (const FAnimationClip* const Walk = Data.FindClip("Andar"))
    {
        // A un cuarto del paso, la pierna izquierda va delante y el brazo izquierdo, detrás. A tres cuartos, al revés.
        const FSkeletonPose Quarter = PoseAt(Data, *Walk, Walk->Duration * 0.25f);
        FARO_EXPECT(BonePosition(Data, Quarter, "Pie_Izq").X > BonePosition(Data, Quarter, "Pie_Der").X + 30.0f);
        FARO_EXPECT(BonePosition(Data, Quarter, "Antebrazo_Izq").X < BonePosition(Data, Quarter, "Antebrazo_Der").X);
        const FSkeletonPose Later = PoseAt(Data, *Walk, Walk->Duration * 0.75f);
        FARO_EXPECT(BonePosition(Data, Later, "Pie_Izq").X < BonePosition(Data, Later, "Pie_Der").X - 30.0f);
        // Los pies no se hunden en el suelo (la planta queda unos 9 cm por debajo del tobillo).
        for (int32 Step = 0; Step < 16; ++Step)
        {
            const FSkeletonPose Pose = PoseAt(Data, *Walk, Walk->Duration * static_cast<float>(Step) / 16.0f);
            const float Lowest = FMath::Min(BonePosition(Data, Pose, "Pie_Izq").Z, BonePosition(Data, Pose, "Pie_Der").Z);
            FARO_EXPECT(Lowest > 4.0f && Lowest < 16.0f);
        }
    }
}

FARO_TEST(Animation, RetargetToSameSkeletonChangesNothing)
{
    const FSkeletalMeshData Data = LoadCharacter(L"Personaje.gltf");
    for (const FAnimationClip& Clip : Data.Clips)
    {
        FRetargetReport Report;
        const FAnimationClip Copy = RetargetClip(Clip, Data.Skeleton, Data.Skeleton, &Report);
        FARO_EXPECT(Report.MissingBones.empty() && Report.MatchedBones == static_cast<int32>(Clip.Tracks.size()));
        const FSkeletonPose A = PoseAt(Data, Clip, Clip.Duration * 0.3f);
        const FSkeletonPose B = PoseAt(Data, Copy, Clip.Duration * 0.3f);
        for (size_t Bone = 0; Bone < A.size(); ++Bone)
        {
            FARO_EXPECT(A[Bone].Equals(B[Bone], 5e-3f));
        }
    }
}

FARO_TEST(Animation, RetargetAdaptsProportionsAndBoneAxes)
{
    const FSkeletalMeshData Tall = LoadCharacter(L"Personaje.gltf");
    const FSkeletalMeshData Short = LoadCharacter(L"Personaje_Bajo.gltf");
    const FAnimationClip* const Run = Tall.FindClip("Correr");
    FARO_EXPECT(Run != nullptr);
    if (Run == nullptr)
    {
        return;
    }
    FRetargetReport Report;
    const FAnimationClip Adapted = RetargetClip(*Run, Tall.Skeleton, Short.Skeleton, &Report);
    FString Error;
    FARO_EXPECT(Adapted.Validate(Short.Skeleton, Error));
    FARO_EXPECT(Report.MissingBones.empty());
    const auto Direction = [](const FSkeletalMeshData& Data, const FSkeletonPose& Pose, std::string_view From, std::string_view To) {
        return (BonePosition(Data, Pose, To) - BonePosition(Data, Pose, From)).GetSafeNormal();
    };
    const float HipRatio = BonePosition(Short, Short.Skeleton.GetRestPose(), "mixamorig:caderas").Z / BonePosition(Tall, Tall.Skeleton.GetRestPose(), "Caderas").Z;
    FARO_EXPECT_NEAR(HipRatio, 0.6f, 0.01f);
    for (const float Phase : {0.0f, 0.2f, 0.45f, 0.8f})
    {
        const FSkeletonPose A = PoseAt(Tall, *Run, Run->Duration * Phase);
        const FSkeletonPose B = PoseAt(Short, Adapted, Run->Duration * Phase);
        // Los miembros apuntan al mismo sitio aunque midan otra cosa y sus ejes sean otros.
        FARO_EXPECT((Direction(Tall, A, "Muslo_Izq", "Pierna_Izq") - Direction(Short, B, "mixamorig:muslo-izq", "mixamorig:pierna-izq")).Length() < 0.03f);
        FARO_EXPECT((Direction(Tall, A, "Pierna_Der", "Pie_Der") - Direction(Short, B, "mixamorig:pierna-der", "mixamorig:pie-der")).Length() < 0.03f);
        FARO_EXPECT((Direction(Tall, A, "Antebrazo_Izq", "Mano_Izq") - Direction(Short, B, "mixamorig:antebrazo-izq", "mixamorig:mano-izq")).Length() < 0.05f);
        const float TallHip = BonePosition(Tall, A, "Caderas").Z - 95.0f;
        const float ShortHip = BonePosition(Short, B, "mixamorig:caderas").Z - 57.0f;
        FARO_EXPECT_NEAR(ShortHip, TallHip * HipRatio, 0.1f);
    }
}

FARO_TEST(Animation, RetargetReportsMissingBones)
{
    const FSkeleton Source = MakeSkeleton();
    FSkeleton Target = MakeSkeleton();
    Target.Bones[1].Name = "Otra";
    FRetargetReport Report;
    const FAnimationClip Clip = RetargetClip(MakeTurnClip(1, 30.0f), Source, Target, &Report);
    FARO_EXPECT(Clip.Tracks.empty() && Report.MatchedBones == 0);
    FARO_EXPECT(Report.MissingBones.size() == 1 && Report.MissingBones[0].View() == "Punta");
}

FARO_TEST(Animation, GltfConvertsAxesCurvesAndWeights)
{
    FSkeletalMeshData Data;
    FString Error;
    FARO_EXPECT(ImportSkeletalGltf(WriteTriangle(L"bueno", 0, 1.0f), Data, Error));
    if (Data.Clips.size() != 1 || Data.Mesh.Skin.size() != 3)
    {
        FARO_EXPECT(false);
        return;
    }
    FARO_EXPECT_NEAR(Data.Mesh.Skin[0].Weight[0], 1.0f, 1e-5f); // venía con peso 2
    const FAnimationClip& Clip = Data.Clips[0];
    FARO_EXPECT_NEAR(Clip.Duration, 1.0f, 1e-5f);
    FARO_EXPECT(Clip.Tracks.size() == 1 && Clip.Tracks[0].Rotation.Times.size() > 50 && Clip.Tracks[0].Translation.bStep);
    // El vértice (1, 0, 0) de glTF es (0, -100, 0) del motor. Girado 90° sobre +Y de glTF va a (0, 0, -1): (-100, 0, 0).
    const auto Move = [&](float Time) {
        return Data.ComputeSkinMatrices(PoseAt(Data, Clip, Time))[0].TransformPosition(FVector3(0, -100, 0));
    };
    FARO_EXPECT((Move(0.0f) - FVector3(0, -100, 0)).Length() < 0.01f);
    FSkeletonPose End = Data.Skeleton.GetRestPose();
    Clip.Sample(1.0f, false, End);
    // La traslación (0, 0, 1) de glTF es (100, 0, 0): aquí se suma al giro y lo compensa.
    FARO_EXPECT(Data.ComputeSkinMatrices(End)[0].TransformPosition(FVector3(0, -100, 0)).Length() < 0.05f);
    const FVector3 Middle = Move(0.5f); // la curva pasa por 45 grados
    FARO_EXPECT((Middle - FVector3(-70.71f, -70.71f, 0)).Length() < 0.2f);
}

FARO_TEST(Animation, GltfRejectsDamagedFiles)
{
    const auto Fails = [](const std::filesystem::path& Path) {
        FSkeletalMeshData Data;
        FString Error;
        const bool bRead = ImportSkeletalGltf(Path, Data, Error);
        return !bRead && !Error.IsEmpty() && Data.Mesh.Vertices.empty() && Data.Skeleton.Bones.empty();
    };
    FARO_EXPECT(Fails(WriteTriangle(L"hueso", 7, 1.0f)));       // hueso que no existe
    FARO_EXPECT(Fails(WriteTriangle(L"tiempo", 0, 0.0f)));      // dos claves en el mismo instante
    FARO_EXPECT(Fails(WriteTriangle(L"pesos", 0, 1.0f, "")));   // piel sin pesos
    FARO_EXPECT(Fails(MeshFile(L"Muestra.gltf")));              // malla sin esqueleto
    FARO_EXPECT(Fails(MeshFile(L"NoExiste.gltf")));
}

FARO_TEST(Animation, ComponentPlaysBlendsAndTransitions)
{
    FAnimationWorld Test;
    USkeletalMeshComponent& Body = *Test.Body;
    FARO_EXPECT(Body.GetMeshData() != nullptr);
    FARO_EXPECT(Body.GetClipName().View() == "Reposo");
    FARO_EXPECT(Body.GetClipNames().size() == 3);
    Test.World->Tick(0.3f);
    FARO_EXPECT_NEAR(Body.GetPhase(), 0.1f, 1e-3f); // dura 3 segundos

    FARO_EXPECT(!Body.PlayClip("NoExiste"));
    const FSkeletonPose Before = Body.GetPose();
    FARO_EXPECT(Body.PlayBlend("Andar", "Correr", 0.25f, 0.2f));
    FARO_EXPECT(Body.IsInTransition());
    for (size_t Bone = 0; Bone < Before.size(); ++Bone)
    {
        FARO_EXPECT(Body.GetPose()[Bone].Equals(Before[Bone], 1e-3f)); // empieza sin salto
    }
    Test.World->Tick(0.1f);
    FARO_EXPECT(Body.IsInTransition() && Body.GetPhase() > 0.0f);
    Test.World->Tick(0.15f);
    FARO_EXPECT(!Body.IsInTransition());
    FARO_EXPECT(Body.GetClipName().View() == "Andar");

    // La pose es la mezcla de los dos clips en la MISMA fase.
    const FSkeletalMeshData& Data = *Body.GetMeshData();
    const float Phase = Body.GetPhase();
    const FAnimationClip& Walk = *Data.FindClip("Andar");
    const FAnimationClip& Run = *Data.FindClip("Correr");
    const FSkeletonPose Expected = BlendPoses(PoseAt(Data, Walk, Phase * Walk.Duration), PoseAt(Data, Run, Phase * Run.Duration), 0.25f);
    for (size_t Bone = 0; Bone < Expected.size(); ++Bone)
    {
        FARO_EXPECT(Body.GetPose()[Bone].Equals(Expected[Bone], 1e-3f));
    }
    // Cambiar solo el peso no reinicia ni funde.
    FARO_EXPECT(Body.PlayBlend("Andar", "Correr", 0.9f));
    FARO_EXPECT(!Body.IsInTransition() && Body.GetPhase() == Phase && Body.GetClipName().View() == "Correr");
    FARO_EXPECT(Body.DescribeAnimation().View().find("Correr") != std::string_view::npos);

    Body.SetPaused(true);
    Test.World->Tick(0.1f);
    FARO_EXPECT(Body.GetPhase() == Phase);
    Body.SetPaused(false);

    // Sin bucle se queda al final, y pedirlo otra vez lo repite.
    FARO_EXPECT(Body.PlayClip("Andar", 0.0f, false));
    Test.World->Tick(1.5f);
    FARO_EXPECT(Body.IsFinished());
    FARO_EXPECT(Body.PlayClip("Andar", 0.0f, false) && !Body.IsFinished());

    USkeletalMeshComponent::SetReduceMotion(true);
    FARO_EXPECT(Body.PlayClip("Reposo", 0.5f) && !Body.IsInTransition());
}

FARO_TEST(Animation, ComponentAcceptsRetargetedClip)
{
    FAnimationWorld Test;
    const FSkeletalMeshData Tall = LoadCharacter(L"Personaje.gltf");
    Test.Body->MeshPath = "/Engine/Meshes/Personaje_Bajo.gltf";
    Test.Body->AnimationName = "";
    FString Error;
    FARO_EXPECT(Test.Body->LoadMesh(Error));
    FARO_EXPECT(Test.Body->GetClipNames().empty() && Test.Body->GetClipName().IsEmpty());
    FARO_EXPECT(Test.Body->AddClip(RetargetClip(*Tall.FindClip("Andar"), Tall.Skeleton, Test.Body->GetMeshData()->Skeleton)));
    FARO_EXPECT(!Test.Body->AddClip(MakeTurnClip(99, 10.0f)));
    FARO_EXPECT(Test.Body->PlayClip("Andar"));
}

FARO_TEST(Animation, WorldSceneCarriesThePose)
{
    FAnimationWorld Test;
    Test.Body->PlayClip("Andar", 0.0f);
    Test.World->Tick(0.25f);
    FWorldRenderScene Scene = GatherWorldRenderScene(*Test.World);
    FARO_EXPECT(Scene.SkeletalMeshes.size() == 1);
    if (!Scene.SkeletalMeshes.empty())
    {
        FARO_EXPECT(Scene.SkeletalMeshes[0].MeshPath.View() == "Meshes/Personaje.gltf");
        FARO_EXPECT(Scene.SkeletalMeshes[0].SkinMatrices.size() == Test.Body->GetMeshData()->Joints.size());
    }
    Test.Body->bVisible = false;
    FARO_EXPECT(GatherWorldRenderScene(*Test.World).SkeletalMeshes.empty());
}

FARO_TEST(Animation, SkinnedMeshIsDrawnInItsPose)
{
    constexpr uint32 Size = 128;
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FRenderDeviceDesc Desc;
    Desc.bUseWarp = true;
    Desc.bDebugLayer = true;
    FARO_EXPECT(Device.Initialize(Desc) && Shaders.Initialize(Device));
    const FSkeletalMeshData Data = LoadCharacter(L"Personaje.gltf");
    FMeshScene Scene;
    FString Error;
    FARO_EXPECT(Scene.LoadMesh(FMeshData(Data.Mesh), Error)); // encuadra la cámara a su medida
    const FStaticMesh* const Mesh = Scene.AddMesh("Personaje", FMeshData(Data.Mesh), Error);
    FARO_EXPECT(Mesh != nullptr && !Scene.CanDrawSkinned(Mesh)); // aún no está en la GPU
    FARO_EXPECT(Scene.Initialize(Device, Shaders));
    FARO_EXPECT(Scene.CanDrawSkinned(Mesh) && !Scene.CanDrawSkinned(nullptr));
    FMeshData WithoutSkin = Data.Mesh;
    WithoutSkin.Skin.clear();
    FARO_EXPECT(!Scene.CanDrawSkinned(Scene.AddMesh("SinPiel", std::move(WithoutSkin), Error)));
    Scene.SetInstancesOnly(true);
    // De perfil: es como se ve la zancada.
    Scene.GetOrbit().Yaw = 90.0f;
    Scene.GetOrbit().Pitch = -10.0f;
    FRenderTarget Target;
    FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
    ID3D11DeviceContext* const Context = Device.GetContext();
    FSceneStyle Style;
    Style.Background = {0, 0, 0, 1};
    Style.bSkyAndFog = false;
    const auto Draw = [&] {
        TArray<FColor> Pixels;
        Target.Bind(Context);
        Target.Clear(Context, Style.Background);
        Scene.Render(Context, Target, Style);
        FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels) && Pixels.size() == Size * Size);
        return Pixels;
    };
    const auto CountDifferent = [](const TArray<FColor>& A, const TArray<FColor>& B) {
        int32 Count = 0;
        for (size_t Index = 0; Index < A.size() && Index < B.size(); ++Index)
        {
            const int32 Difference = std::abs(A[Index].R - B[Index].R) + std::abs(A[Index].G - B[Index].G) + std::abs(A[Index].B - B[Index].B);
            Count += Difference > 24 ? 1 : 0;
        }
        return Count;
    };
    const TArray<FColor> Empty = Draw();
    Scene.SetInstances({FMatrix44::Identity});
    const TArray<FColor> Static = Draw();
    FARO_EXPECT(CountDifferent(Empty, Static) > 300);

    // En reposo, la malla con huesos sale igual que la misma malla sin ellos.
    Scene.SetInstances({});
    Scene.SetSkinnedInstances({{Mesh, FMatrix44::Identity, Data.ComputeSkinMatrices(Data.Skeleton.GetRestPose()), true}});
    FARO_EXPECT(CountDifferent(Static, Draw()) < 20);

    const FAnimationClip* const Run = Data.FindClip("Correr");
    const TArray<FMatrix44> RunPose = Data.ComputeSkinMatrices(PoseAt(Data, *Run, Run->Duration * 0.25f));
    Scene.SetSkinnedInstances({{Mesh, FMatrix44::Identity, RunPose, true}});
    const TArray<FColor> Running = Draw();
    FARO_EXPECT(CountDifferent(Static, Running) > 200);

    // Con suelo se ve la sombra, y es suya: sin proyectarla cambia la imagen.
    Style.bSkyAndFog = true;
    const TArray<FColor> WithShadow = Draw();
    Scene.SetSkinnedInstances({{Mesh, FMatrix44::Identity, RunPose, false}});
    FARO_EXPECT(CountDifferent(WithShadow, Draw()) > 50);

    // Alto contraste: solo los dos colores del sistema, con contorno, y con la pose.
    Style.bSkyAndFog = false;
    Style.bHighContrast = true;
    Style.Foreground = {1, 1, 1, 1};
    bool bOnlySystemColors = true;
    int32 Foreground = 0;
    for (const FColor& Pixel : Draw())
    {
        const bool bWhite = Pixel.R == 255 && Pixel.G == 255 && Pixel.B == 255;
        bOnlySystemColors = bOnlySystemColors && (bWhite || (Pixel.R == 0 && Pixel.G == 0 && Pixel.B == 0));
        Foreground += bWhite ? 1 : 0;
    }
    FARO_EXPECT(bOnlySystemColors && Foreground > 100);

    // Al quitar la malla, sus copias se van con ella: nada queda apuntando a memoria liberada.
    Scene.RemoveMesh("Personaje");
    FARO_EXPECT(Scene.GetSkinnedInstances().empty());
}
