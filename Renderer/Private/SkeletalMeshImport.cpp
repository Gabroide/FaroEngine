// SkeletalMeshImport.cpp — mallas con esqueleto y animaciones desde glTF 2.0 (ver SkeletalMesh.h).
//
// Ejes. MeshData.h convierte puntos con v' = C·v, donde C es una reflexión. Una transformación entera se
// convierte con M' = C·M·C⁻¹, y para sus tres partes eso significa:
//   - traslación: como un punto, con la escala de unidades;
//   - giro: el eje se convierte como un punto y además se invierte, porque una reflexión cambia el
//     sentido en que se gira;
//   - escala: solo se reordenan los ejes (sin signo ni unidades).
#include "SkeletalMesh.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "GltfImport.h"
#include "RendererModule.h"
#include "String/Text.h"

namespace Faro::Renderer
{
    namespace
    {
        constexpr float BakeRate = 60.0f;      // muestras por segundo al convertir curvas cúbicas
        constexpr int32 MaxBakeSamples = 256;  // entre dos claves: un archivo raro no debe llenar la memoria

        FVector3 ConvertScale(const float (&S)[3]) noexcept { return {S[2], S[0], S[1]}; }
        FQuat ConvertRotation(float X, float Y, float Z, float W) noexcept
        {
            const FVector3 Axis = ConvertRightHandedYUp(X, Y, Z);
            return FQuat(-Axis.X, -Axis.Y, -Axis.Z, W).GetNormalized();
        }

        // Matriz de glTF (por columnas, vectores columna) a la del motor (por filas, vectores fila).
        FMatrix44 ConvertMatrix(const float (&M)[16], float Scale) noexcept
        {
            const auto Column = [&M](int Index) { return ConvertRightHandedYUp(M[Index * 4], M[Index * 4 + 1], M[Index * 4 + 2]); };
            // La fila i es la imagen del eje i del motor: X = Z de glTF, Y = -X, Z = Y.
            return {FVector4(Column(2), 0.0f), FVector4(-Column(0), 0.0f), FVector4(Column(1), 0.0f), FVector4(Column(3) * Scale, 1.0f)};
        }

        // Giro de una matriz por filas sin escala (método de Shepperd: divide siempre por el mayor término).
        FQuat MatrixToQuat(const FVector3& X, const FVector3& Y, const FVector3& Z) noexcept
        {
            const float Trace = X.X + Y.Y + Z.Z;
            if (Trace > 0.0f)
            {
                const float S = FMath::Sqrt(Trace + 1.0f) * 2.0f;
                return FQuat((Y.Z - Z.Y) / S, (Z.X - X.Z) / S, (X.Y - Y.X) / S, 0.25f * S).GetNormalized();
            }
            if (X.X >= Y.Y && X.X >= Z.Z)
            {
                const float S = FMath::Sqrt(1.0f + X.X - Y.Y - Z.Z) * 2.0f;
                return FQuat(0.25f * S, (X.Y + Y.X) / S, (Z.X + X.Z) / S, (Y.Z - Z.Y) / S).GetNormalized();
            }
            if (Y.Y >= Z.Z)
            {
                const float S = FMath::Sqrt(1.0f + Y.Y - X.X - Z.Z) * 2.0f;
                return FQuat((X.Y + Y.X) / S, 0.25f * S, (Y.Z + Z.Y) / S, (Z.X - X.Z) / S).GetNormalized();
            }
            const float S = FMath::Sqrt(1.0f + Z.Z - X.X - Y.Y) * 2.0f;
            return FQuat((Z.X + X.Z) / S, (Y.Z + Z.Y) / S, 0.25f * S, (X.Y - Y.X) / S).GetNormalized();
        }

        FTransform ReadLocalTransform(const cgltf_node& Node, float Scale)
        {
            if (!Node.has_matrix)
            {
                const float T[3] = {Node.translation[0], Node.translation[1], Node.translation[2]};
                const float S[3] = {Node.scale[0], Node.scale[1], Node.scale[2]};
                return {ConvertRotation(Node.rotation[0], Node.rotation[1], Node.rotation[2], Node.rotation[3]),
                        ConvertRightHandedYUp(T[0], T[1], T[2]) * Scale, ConvertScale(S)};
            }
            float M[16];
            std::copy(std::begin(Node.matrix), std::end(Node.matrix), std::begin(M));
            const FMatrix44 Matrix = ConvertMatrix(M, Scale);
            FVector3 Axes[3];
            float Lengths[3];
            for (int Row = 0; Row < 3; ++Row)
            {
                Axes[Row] = {Matrix.M[Row][0], Matrix.M[Row][1], Matrix.M[Row][2]};
                Lengths[Row] = Axes[Row].Length();
            }
            // Un giro no puede reflejar: si la matriz lo hace, el signo pasa a la escala.
            if (Matrix.Determinant() < 0.0f)
            {
                Lengths[0] = -Lengths[0];
            }
            for (int Row = 0; Row < 3; ++Row)
            {
                Axes[Row] = FMath::Abs(Lengths[Row]) > 1e-8f ? Axes[Row] / Lengths[Row] : FVector3::Zero;
            }
            return {MatrixToQuat(Axes[0], Axes[1], Axes[2]), Matrix.GetOrigin(), {Lengths[0], Lengths[1], Lengths[2]}};
        }

        // Entre dos claves de una curva cúbica (Hermite): valores V y tangentes M por segundo.
        float EvaluateCubic(float V0, float M0, float V1, float M1, float Step, float T) noexcept
        {
            const float T2 = T * T;
            const float T3 = T2 * T;
            return (2.0f * T3 - 3.0f * T2 + 1.0f) * V0 + (T3 - 2.0f * T2 + T) * Step * M0 + (3.0f * T2 - 2.0f * T3) * V1 + (T3 - T2) * Step * M1;
        }

        // Lee una pista. Las curvas cúbicas se convierten en claves lineales muy seguidas: a 60 por segundo no
        // se distinguen, y al reproducir solo hay un caso que resolver.
        template <int Components, typename T, typename FConvert>
        bool ReadTrack(const cgltf_animation_sampler& Sampler, TAnimationTrack<T>& Out, const FConvert& Convert)
        {
            const bool bCubic = Sampler.interpolation == cgltf_interpolation_type_cubic_spline;
            const cgltf_size Count = Sampler.input != nullptr ? Sampler.input->count : 0;
            if (Count == 0 || Sampler.output == nullptr || Sampler.output->count != Count * (bCubic ? 3 : 1))
            {
                return false;
            }
            Out.bStep = Sampler.interpolation == cgltf_interpolation_type_step;
            const auto ReadValue = [&](cgltf_size Index, float (&Value)[4]) {
                return cgltf_accessor_read_float(Sampler.output, Index, Value, Components) &&
                       std::all_of(Value, Value + Components, [](float Number) { return std::isfinite(Number); });
            };
            float PreviousTime = 0.0f;
            float PreviousValue[4] = {};
            float PreviousTangent[4] = {};
            for (cgltf_size Key = 0; Key < Count; ++Key)
            {
                float Time = 0.0f;
                float Value[4] = {};
                if (!cgltf_accessor_read_float(Sampler.input, Key, &Time, 1) || !std::isfinite(Time) || Time < 0.0f ||
                    (Key > 0 && Time <= PreviousTime) || !ReadValue(bCubic ? Key * 3 + 1 : Key, Value))
                {
                    return false;
                }
                if (bCubic)
                {
                    float In[4] = {};
                    float OutTangent[4] = {};
                    if (!ReadValue(Key * 3, In) || !ReadValue(Key * 3 + 2, OutTangent))
                    {
                        return false;
                    }
                    const float Step = Time - PreviousTime;
                    const int32 Samples = Key > 0 ? static_cast<int32>(FMath::Clamp(std::ceil(Step * BakeRate), 1.0f, static_cast<float>(MaxBakeSamples))) : 1;
                    for (int32 Sample = 1; Sample < Samples; ++Sample)
                    {
                        const float Alpha = static_cast<float>(Sample) / static_cast<float>(Samples);
                        const float SampleTime = PreviousTime + Step * Alpha;
                        if (SampleTime <= Out.Times.back() || SampleTime >= Time)
                        {
                            continue; // dos claves casi pegadas: no hay sitio para otra en medio
                        }
                        float Mixed[4] = {};
                        for (int K = 0; K < Components; ++K)
                        {
                            Mixed[K] = EvaluateCubic(PreviousValue[K], PreviousTangent[K], Value[K], In[K], Step, Alpha);
                        }
                        Out.Times.push_back(SampleTime);
                        Out.Values.push_back(Convert(Mixed));
                    }
                    std::copy(std::begin(OutTangent), std::end(OutTangent), std::begin(PreviousTangent));
                }
                Out.Times.push_back(Time);
                Out.Values.push_back(Convert(Value));
                PreviousTime = Time;
                std::copy(std::begin(Value), std::end(Value), std::begin(PreviousValue));
            }
            return true;
        }

        class FSkeletalImport
        {
        public:
            FSkeletalImport(const cgltf_data& InData, FSkeletalMeshData& InOut, float InScale) : Data(InData), Out(InOut), Scale(InScale) {}

            bool Run(FString& OutError)
            {
                const bool bOk = BuildSkeleton() && ReadMeshes() && ReadClips();
                OutError = Error;
                return bOk;
            }

        private:
            // Huesos = las articulaciones de las pieles, los nodos con malla rígida y todos sus antepasados. Los
            // antepasados cuentan porque también pueden colocar, escalar o animar al personaje entero.
            bool BuildSkeleton()
            {
                std::map<const cgltf_node*, int32> Depths;
                const auto Add = [&Depths](const cgltf_node* Node) {
                    for (; Node != nullptr && !Depths.contains(Node); Node = Node->parent)
                    {
                        // Subir hasta la raíz termina siempre: cgltf_validate rechaza los ciclos.
                        int32 Depth = 0;
                        for (const cgltf_node* Parent = Node->parent; Parent != nullptr; Parent = Parent->parent)
                        {
                            ++Depth;
                        }
                        Depths.emplace(Node, Depth);
                    }
                };
                for (cgltf_size Skin = 0; Skin < Data.skins_count; ++Skin)
                {
                    for (cgltf_size Joint = 0; Joint < Data.skins[Skin].joints_count; ++Joint)
                    {
                        Add(Data.skins[Skin].joints[Joint]);
                    }
                }
                if (Depths.empty())
                {
                    Error = FARO_TEXT("Assets", "SinPiel", "El archivo no tiene ninguna malla con esqueleto.").ToString();
                    return false;
                }
                for (cgltf_size Index = 0; Index < Data.nodes_count; ++Index)
                {
                    if (Data.nodes[Index].mesh != nullptr && Data.nodes[Index].skin == nullptr)
                    {
                        Add(&Data.nodes[Index]);
                    }
                }
                TArray<const cgltf_node*> Nodes;
                // En el orden del archivo y no en el del mapa (direcciones de memoria): siempre sale igual.
                for (cgltf_size Index = 0; Index < Data.nodes_count; ++Index)
                {
                    if (Depths.contains(&Data.nodes[Index]))
                    {
                        Nodes.push_back(&Data.nodes[Index]);
                    }
                }
                std::ranges::stable_sort(Nodes, {}, [&Depths](const cgltf_node* Node) { return Depths[Node]; });
                for (const cgltf_node* const Node : Nodes)
                {
                    FSkeletonBone Bone;
                    Bone.Name = Node->name != nullptr ? FString(Node->name) : FString::Printf("Nodo_{}", Node - Data.nodes);
                    Bone.Parent = Node->parent != nullptr ? BoneByNode.at(Node->parent) : -1;
                    Bone.LocalRest = ReadLocalTransform(*Node, Scale);
                    BoneByNode.emplace(Node, static_cast<int32>(Out.Skeleton.Bones.size()));
                    Out.Skeleton.Bones.push_back(std::move(Bone));
                }
                return true;
            }

            bool FindOrAddJoint(int32 Bone, const FMatrix44& InverseBind, uint8& OutIndex)
            {
                for (size_t Index = 0; Index < Out.Joints.size(); ++Index)
                {
                    if (Out.Joints[Index].Bone == Bone && Out.Joints[Index].InverseBind.Equals(InverseBind, 1e-5f))
                    {
                        OutIndex = static_cast<uint8>(Index);
                        return true;
                    }
                }
                if (Out.Joints.size() >= MaxSkinJoints)
                {
                    Error = FormatText(FARO_TEXT("Assets", "DemasiadosHuesos", "La malla usa más de {} huesos, el máximo que se admite."), MaxSkinJoints);
                    return false;
                }
                OutIndex = static_cast<uint8>(Out.Joints.size());
                Out.Joints.push_back({Bone, InverseBind});
                return true;
            }

            bool ReadMeshes()
            {
                Gltf::FContext Context;
                Context.Data = &Data;
                Context.Out = &Out.Mesh;
                Context.Scale = Scale;
                Context.bSkinned = true;
                // La posición de la malla la dan sus huesos: glTF manda ignorar la del nodo de una malla con piel.
                const float Identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                for (cgltf_size Index = 0; Index < Data.nodes_count; ++Index)
                {
                    const cgltf_node& Node = Data.nodes[Index];
                    if (Node.mesh == nullptr)
                    {
                        continue;
                    }
                    std::vector<uint8> SkinJoints;
                    if (Node.skin != nullptr)
                    {
                        const cgltf_accessor* const Binds = Node.skin->inverse_bind_matrices;
                        for (cgltf_size Joint = 0; Joint < Node.skin->joints_count; ++Joint)
                        {
                            float M[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                            if (Binds != nullptr &&
                                (!cgltf_accessor_read_float(Binds, Joint, M, 16) || !std::ranges::all_of(M, [](float Value) { return std::isfinite(Value); })))
                            {
                                Error = FARO_TEXT("Assets", "PielMatrices", "Las matrices de unión de la piel no se pueden leer.").ToString();
                                return false;
                            }
                            uint8 Entry = 0;
                            if (!FindOrAddJoint(BoneByNode.at(Node.skin->joints[Joint]), ConvertMatrix(M, Scale), Entry))
                            {
                                return false;
                            }
                            SkinJoints.push_back(Entry);
                        }
                        Context.SkinJoints = &SkinJoints;
                    }
                    else
                    {
                        Context.SkinJoints = nullptr;
                        if (!FindOrAddJoint(BoneByNode.at(&Node), FMatrix44::Identity, Context.RigidJoint))
                        {
                            return false;
                        }
                    }
                    for (cgltf_size Primitive = 0; Primitive < Node.mesh->primitives_count; ++Primitive)
                    {
                        if (!Gltf::AppendPrimitive(Context, Node.mesh->primitives[Primitive], Identity))
                        {
                            Error = Context.Error;
                            return false;
                        }
                    }
                }
                return true;
            }

            bool ReadClips()
            {
                for (cgltf_size Index = 0; Index < Data.animations_count; ++Index)
                {
                    const cgltf_animation& Animation = Data.animations[Index];
                    FAnimationClip Clip;
                    Clip.Name = Animation.name != nullptr ? FString(Animation.name) : FString::Printf("Animacion_{}", Index + 1);
                    std::map<int32, FBoneTrack> Tracks; // glTF reparte cada hueso en varios canales
                    for (cgltf_size Channel = 0; Channel < Animation.channels_count; ++Channel)
                    {
                        const cgltf_animation_channel& Source = Animation.channels[Channel];
                        const auto Bone = BoneByNode.find(Source.target_node);
                        if (Bone == BoneByNode.end() || Source.sampler == nullptr)
                        {
                            continue; // anima una cámara, una luz u otra cosa que no es del personaje
                        }
                        FBoneTrack& Track = Tracks[Bone->second];
                        Track.Bone = Bone->second;
                        bool bOk = true;
                        switch (Source.target_path)
                        {
                        case cgltf_animation_path_type_translation:
                            Track.Translation = {};
                            bOk = ReadTrack<3>(*Source.sampler, Track.Translation,
                                               [this](const float (&V)[4]) { return ConvertRightHandedYUp(V[0], V[1], V[2]) * Scale; });
                            break;
                        case cgltf_animation_path_type_rotation:
                            Track.Rotation = {};
                            bOk = ReadTrack<4>(*Source.sampler, Track.Rotation,
                                               [](const float (&V)[4]) { return ConvertRotation(V[0], V[1], V[2], V[3]); });
                            break;
                        case cgltf_animation_path_type_scale:
                            Track.Scale = {};
                            bOk = ReadTrack<3>(*Source.sampler, Track.Scale, [](const float (&V)[4]) { return FVector3(V[2], V[0], V[1]); });
                            break;
                        default:
                            break; // los pesos de formas (morph targets) no se admiten
                        }
                        if (!bOk)
                        {
                            Error = FormatText(FARO_TEXT("Assets", "ClipDanado", "La animación «{}» tiene claves que no son válidas."), Clip.Name);
                            return false;
                        }
                        for (const TArray<float>* const Times : {&Track.Translation.Times, &Track.Rotation.Times, &Track.Scale.Times})
                        {
                            Clip.Duration = Times->empty() ? Clip.Duration : FMath::Max(Clip.Duration, Times->back());
                        }
                    }
                    for (auto& [Bone, Track] : Tracks)
                    {
                        Clip.Tracks.push_back(std::move(Track));
                    }
                    if (!Clip.Tracks.empty())
                    {
                        Out.Clips.push_back(std::move(Clip));
                    }
                }
                return true;
            }

            const cgltf_data& Data;
            FSkeletalMeshData& Out;
            float Scale;
            FString Error;
            std::map<const cgltf_node*, int32> BoneByNode;
        };

        // Los límites de los vértices tal como están en el archivo no sirven: pueden venir en otra escala o
        // tumbados, y es el esqueleto quien los coloca.
        void ComputeRestBounds(FSkeletalMeshData& Data)
        {
            const TArray<FMatrix44> Palette = Data.ComputeSkinMatrices(Data.Skeleton.GetRestPose());
            FMeshData& Mesh = Data.Mesh;
            for (size_t Index = 0; Index < Mesh.Vertices.size(); ++Index)
            {
                const float* const P = Mesh.Vertices[Index].Position;
                FVector3 Position;
                for (int K = 0; K < 4; ++K)
                {
                    Position += Palette[Mesh.Skin[Index].Joint[K]].TransformPosition({P[0], P[1], P[2]}) * Mesh.Skin[Index].Weight[K];
                }
                const auto Merge = [&](float FVector3::*Axis) {
                    Mesh.BoundsMin.*Axis = Index == 0 ? Position.*Axis : FMath::Min(Mesh.BoundsMin.*Axis, Position.*Axis);
                    Mesh.BoundsMax.*Axis = Index == 0 ? Position.*Axis : FMath::Max(Mesh.BoundsMax.*Axis, Position.*Axis);
                };
                Merge(&FVector3::X);
                Merge(&FVector3::Y);
                Merge(&FVector3::Z);
            }
        }
    }

    const FAnimationClip* FSkeletalMeshData::FindClip(std::string_view Name) const noexcept
    {
        const auto It = std::ranges::find_if(Clips, [Name](const FAnimationClip& Clip) { return Clip.Name.View() == Name; });
        return It != Clips.end() ? &*It : nullptr;
    }

    TArray<FMatrix44> FSkeletalMeshData::ComputeSkinMatrices(const FSkeletonPose& Pose) const
    {
        const TArray<FMatrix44> Globals = Skeleton.ComputeGlobalMatrices(Pose);
        TArray<FMatrix44> Out;
        Out.reserve(Joints.size());
        for (const FSkinJoint& Joint : Joints)
        {
            Out.push_back(Joint.InverseBind * Globals[static_cast<size_t>(Joint.Bone)]);
        }
        return Out;
    }

    bool FSkeletalMeshData::Validate(FString& OutError) const
    {
        if (!Mesh.Validate(OutError) || !Skeleton.Validate(OutError))
        {
            return false;
        }
        const auto IsBadJoint = [this](const FSkinJoint& Joint) { return Joint.Bone < 0 || static_cast<size_t>(Joint.Bone) >= Skeleton.Bones.size(); };
        const auto IsBadVertex = [this](const FSkinVertex& Vertex) {
            return std::ranges::any_of(Vertex.Joint, [this](uint8 Joint) { return Joint >= Joints.size(); });
        };
        if (Mesh.Skin.empty() || Joints.empty() || Joints.size() > MaxSkinJoints || std::ranges::any_of(Joints, IsBadJoint) ||
            std::ranges::any_of(Mesh.Skin, IsBadVertex))
        {
            OutError = FARO_TEXT("Assets", "PielHueso", "Un vértice sigue a un hueso que no existe.").ToString();
            return false;
        }
        return std::ranges::all_of(Clips, [&](const FAnimationClip& Clip) { return Clip.Validate(Skeleton, OutError); });
    }

    bool ImportSkeletalGltf(const std::filesystem::path& Path, FSkeletalMeshData& Out, FString& OutError, const FMeshImportOptions& Options)
    {
        Out = {};
        Gltf::FFile File;
        if (!Gltf::Open(Path, File, OutError))
        {
            return false;
        }
        Out.Mesh.Name = FString(Path.stem().u8string());
        Gltf::ReadMaterials(File, Path.parent_path(), Out.Mesh.Materials);
        if (!FSkeletalImport(*File.Data, Out, Options.UnitScale).Run(OutError) || !Out.Validate(OutError))
        {
            OutError = FString::Printf("«{}»: {}", FString(Path.filename().u8string()), OutError);
            Out = {};
            return false;
        }
        ComputeRestBounds(Out);
        FARO_LOG(LogRenderer, Log, "Malla con esqueleto «{}» importada: {} vértices, {} huesos, {} animaciones.", Out.Mesh.Name,
                 Out.Mesh.Vertices.size(), Out.Skeleton.Bones.size(), Out.Clips.size());
        return true;
    }
}
