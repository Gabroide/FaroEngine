// MeshImport.cpp — importadores glTF 2.0 (con cgltf) y OBJ/MTL (analizador propio).
// Ver MeshData.h para el formato de salida y la conversión de ejes.
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <tuple>

#include "GltfImport.h"
#include "RendererModule.h"
#include "String/Text.h"

namespace Faro::Renderer
{
    namespace
    {
        void StorePosition(FMeshVertex& Vertex, const FVector3& P) noexcept
        {
            Vertex.Position[0] = P.X;
            Vertex.Position[1] = P.Y;
            Vertex.Position[2] = P.Z;
        }
        void StoreNormal(FMeshVertex& Vertex, const FVector3& N) noexcept
        {
            Vertex.Normal[0] = N.X;
            Vertex.Normal[1] = N.Y;
            Vertex.Normal[2] = N.Z;
        }

        [[nodiscard]] FString PathToString(const std::filesystem::path& Path) { return FString(Path.u8string()); }

        // ================================================================== glTF
        [[nodiscard]] FString DescribeGltfResult(cgltf_result Result)
        {
            switch (Result)
            {
            case cgltf_result_data_too_short:
            case cgltf_result_unknown_format:
            case cgltf_result_invalid_json:
            case cgltf_result_invalid_gltf:
                return FARO_TEXT("Assets", "GltfNoValido", "el archivo no es un glTF 2.0 válido").ToString();
            case cgltf_result_file_not_found:
                return FARO_TEXT("Assets", "GltfNoEsta", "no se encuentra el archivo (o uno de sus búferes)").ToString();
            case cgltf_result_io_error:
                return FARO_TEXT("Assets", "GltfDisco", "error de lectura del disco").ToString();
            case cgltf_result_out_of_memory:
                return FARO_TEXT("Assets", "GltfMemoria", "memoria insuficiente").ToString();
            case cgltf_result_legacy_gltf:
                return FARO_TEXT("Assets", "GltfAntiguo", "es glTF 1.0 (solo se admite 2.0)").ToString();
            default:
                return FARO_TEXT("Assets", "GltfError", "error desconocido").ToString();
            }
        }

        // Rellena una referencia de textura a partir de la imagen de glTF (archivo, data: o bufferView).
        void ReadGltfImage(const cgltf_options& Options, const cgltf_texture_view& View, const std::filesystem::path& BaseDir,
                           FMeshTextureRef& Out)
        {
            if (View.texture == nullptr || View.texture->image == nullptr)
            {
                return;
            }
            const cgltf_image* Image = View.texture->image;
            if (Image->buffer_view != nullptr)
            {
                const uint8* Bytes = cgltf_buffer_view_data(Image->buffer_view);
                if (Bytes != nullptr)
                {
                    Out.EmbeddedBytes.assign(Bytes, Bytes + Image->buffer_view->size);
                }
                return;
            }
            if (Image->uri == nullptr)
            {
                return;
            }
            const std::string_view Uri(Image->uri);
            if (Uri.starts_with("data:"))
            {
                const size_t Comma = Uri.find(";base64,");
                if (Comma == std::string_view::npos)
                {
                    return;
                }
                const char* Base64 = Image->uri + Comma + 8;
                const size_t Length = std::strlen(Base64);
                size_t Padding = 0;
                while (Padding < Length && Padding < 2 && Base64[Length - 1 - Padding] == '=')
                {
                    ++Padding;
                }
                const size_t Size = Length / 4 * 3 - Padding;
                void* Decoded = nullptr;
                if (cgltf_load_buffer_base64(&Options, Size, Base64, &Decoded) == cgltf_result_success)
                {
                    const uint8* Bytes = static_cast<const uint8*>(Decoded);
                    Out.EmbeddedBytes.assign(Bytes, Bytes + Size);
                    std::free(Decoded); // cgltf reserva con malloc (opciones por defecto)
                }
                return;
            }
            // Ruta relativa al .gltf, posiblemente con escapes %XX ("mi%20textura.png").
            std::string Decoded(Uri);
            Decoded.resize(cgltf_decode_uri(Decoded.data()));
            Out.Path = BaseDir / std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(Decoded.data()), Decoded.size()));
        }

        void ReadGltfMaterial(const cgltf_options& Options, const cgltf_material& Source, const std::filesystem::path& BaseDir,
                              FMeshMaterialDesc& Out)
        {
            Out.Name = FString(Source.name != nullptr ? Source.name : "Material");
            if (Source.has_pbr_metallic_roughness)
            {
                const cgltf_pbr_metallic_roughness& Pbr = Source.pbr_metallic_roughness;
                Out.BaseColor = {Pbr.base_color_factor[0], Pbr.base_color_factor[1], Pbr.base_color_factor[2], Pbr.base_color_factor[3]};
                Out.Metallic = Pbr.metallic_factor;
                Out.Roughness = Pbr.roughness_factor;
                ReadGltfImage(Options, Pbr.base_color_texture, BaseDir, Out.BaseColorTexture);
                ReadGltfImage(Options, Pbr.metallic_roughness_texture, BaseDir, Out.MetallicRoughnessTexture);
            }
            const float Strength = Source.has_emissive_strength ? Source.emissive_strength.emissive_strength : 1.0f;
            Out.Emissive = {Source.emissive_factor[0] * Strength, Source.emissive_factor[1] * Strength, Source.emissive_factor[2] * Strength,
                            1.0f};
            Out.NormalScale = Source.normal_texture.texture != nullptr ? Source.normal_texture.scale : 1.0f;
            ReadGltfImage(Options, Source.normal_texture, BaseDir, Out.NormalTexture);
            ReadGltfImage(Options, Source.emissive_texture, BaseDir, Out.EmissiveTexture);
        }

        // Los cuatro huesos de un vértice, ya como entradas de la paleta y con pesos que suman 1.
        bool ReadSkinVertex(Gltf::FContext& Context, const cgltf_accessor* Joints, const cgltf_accessor* Weights, cgltf_size Index,
                            FSkinVertex& Out)
        {
            if (Context.SkinJoints == nullptr)
            {
                Out.Joint[0] = Context.RigidJoint;
                Out.Weight[0] = 1.0f;
                return true;
            }
            cgltf_uint Raw[4] = {};
            float Weight[4] = {};
            if (Joints == nullptr || Weights == nullptr || !cgltf_accessor_read_uint(Joints, Index, Raw, 4) ||
                !cgltf_accessor_read_float(Weights, Index, Weight, 4))
            {
                Context.Error = FARO_TEXT("Assets", "PielSinPesos", "Una malla con piel no dice qué huesos mueven sus vértices.").ToString();
                return false;
            }
            float Total = 0.0f;
            for (int K = 0; K < 4; ++K)
            {
                // Un peso negativo o que no es un número deformaría la malla sin remedio: cuenta como cero.
                Weight[K] = std::isfinite(Weight[K]) && Weight[K] > 0.0f ? Weight[K] : 0.0f;
                Total += Weight[K];
            }
            if (!(Total > 0.0f) || !std::isfinite(Total))
            {
                Weight[0] = Total = 1.0f;
                Weight[1] = Weight[2] = Weight[3] = 0.0f;
            }
            for (int K = 0; K < 4; ++K)
            {
                if (Weight[K] <= 0.0f)
                {
                    continue; // el índice de un hueso sin peso puede ser cualquier cosa
                }
                if (Raw[K] >= Context.SkinJoints->size())
                {
                    Context.Error = FARO_TEXT("Assets", "PielHueso", "Un vértice sigue a un hueso que no existe.").ToString();
                    return false;
                }
                Out.Joint[K] = (*Context.SkinJoints)[Raw[K]];
                Out.Weight[K] = Weight[K] / Total;
            }
            return true;
        }

        bool AppendNode(Gltf::FContext& Context, const cgltf_node& Node, int Depth)
        {
            if (Depth > 64)
            {
                Context.Error = FARO_TEXT("Assets", "MallaNodos", "La jerarquía de nodos es demasiado profunda (¿un ciclo?).").ToString();
                return false;
            }
            if (Node.mesh != nullptr)
            {
                float M[16];
                cgltf_node_transform_world(&Node, M);
                for (cgltf_size Index = 0; Index < Node.mesh->primitives_count; ++Index)
                {
                    if (!Gltf::AppendPrimitive(Context, Node.mesh->primitives[Index], M))
                    {
                        return false;
                    }
                }
            }
            for (cgltf_size Index = 0; Index < Node.children_count; ++Index)
            {
                if (!AppendNode(Context, *Node.children[Index], Depth + 1))
                {
                    return false;
                }
            }
            return true;
        }

        // ================================================================== OBJ
        [[nodiscard]] std::string_view Trim(std::string_view Text) noexcept
        {
            while (!Text.empty() && (Text.front() == ' ' || Text.front() == '\t' || Text.front() == '\r'))
            {
                Text.remove_prefix(1);
            }
            while (!Text.empty() && (Text.back() == ' ' || Text.back() == '\t' || Text.back() == '\r'))
            {
                Text.remove_suffix(1);
            }
            return Text;
        }

        // Separa la primera palabra del resto de la línea.
        [[nodiscard]] std::string_view NextToken(std::string_view& Text) noexcept
        {
            Text = Trim(Text);
            size_t End = 0;
            while (End < Text.size() && Text[End] != ' ' && Text[End] != '\t')
            {
                ++End;
            }
            const std::string_view Token = Text.substr(0, End);
            Text.remove_prefix(End);
            return Token;
        }

        // from_chars no depende de la configuración regional: "0.5" se lee igual en cualquier idioma.
        bool ParseFloat(std::string_view Token, float& Out) noexcept
        {
            if (!Token.empty() && Token.front() == '+')
            {
                Token.remove_prefix(1);
            }
            const auto Result = std::from_chars(Token.data(), Token.data() + Token.size(), Out);
            return Result.ec == std::errc{};
        }

        bool ParseInt(std::string_view Token, int64& Out) noexcept
        {
            const auto Result = std::from_chars(Token.data(), Token.data() + Token.size(), Out);
            return Result.ec == std::errc{};
        }

        [[nodiscard]] std::filesystem::path MakePath(const std::filesystem::path& BaseDir, std::string_view Relative)
        {
            std::string Clean(Relative);
            for (char& Character : Clean)
            {
                if (Character == '\\')
                {
                    Character = '/';
                }
            }
            return BaseDir / std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(Clean.data()), Clean.size()));
        }

        // Las órdenes map_* pueden llevar opciones ("-bm 1.0 textura.png"): la ruta es lo último.
        [[nodiscard]] std::string_view LastToken(std::string_view Text) noexcept
        {
            Text = Trim(Text);
            const size_t Space = Text.find_last_of(" \t");
            return Space == std::string_view::npos ? Text : Text.substr(Space + 1);
        }

        void ParseMtl(std::string_view Text, const std::filesystem::path& BaseDir, TArray<FMeshMaterialDesc>& Materials)
        {
            FMeshMaterialDesc* Current = nullptr;
            while (!Text.empty())
            {
                const size_t LineEnd = Text.find('\n');
                std::string_view Line = Text.substr(0, LineEnd);
                Text.remove_prefix(LineEnd == std::string_view::npos ? Text.size() : LineEnd + 1);
                const std::string_view Keyword = NextToken(Line);
                if (Keyword == "newmtl")
                {
                    FMeshMaterialDesc Desc;
                    Desc.Name = FString(Trim(Line));
                    Desc.Metallic = 0.0f; // OBJ es un formato no metálico salvo que diga "Pm"
                    Desc.Roughness = 0.6f;
                    Materials.push_back(std::move(Desc));
                    Current = &Materials.back();
                    continue;
                }
                if (Current == nullptr)
                {
                    continue;
                }
                float V[3] = {};
                const auto ReadVector = [&](std::string_view Rest) {
                    for (float& Component : V)
                    {
                        ParseFloat(NextToken(Rest), Component);
                    }
                };
                if (Keyword == "Kd")
                {
                    ReadVector(Line);
                    Current->BaseColor = {V[0], V[1], V[2], Current->BaseColor.A};
                }
                else if (Keyword == "Ke")
                {
                    ReadVector(Line);
                    Current->Emissive = {V[0], V[1], V[2], 1.0f};
                }
                else if (Keyword == "d")
                {
                    ParseFloat(NextToken(Line), Current->BaseColor.A);
                }
                else if (Keyword == "Ns")
                {
                    // Exponente especular de Phong → rugosidad (aproximación habitual √(2 / (Ns + 2))).
                    float Ns = 0.0f;
                    if (ParseFloat(NextToken(Line), Ns))
                    {
                        Current->Roughness = FMath::Clamp(std::sqrt(2.0f / (FMath::Max(Ns, 0.0f) + 2.0f)), 0.0f, 1.0f);
                    }
                }
                else if (Keyword == "Pr")
                {
                    ParseFloat(NextToken(Line), Current->Roughness);
                }
                else if (Keyword == "Pm")
                {
                    ParseFloat(NextToken(Line), Current->Metallic);
                }
                else if (Keyword == "map_Kd")
                {
                    Current->BaseColorTexture.Path = MakePath(BaseDir, LastToken(Line));
                }
                else if (Keyword == "map_Ke")
                {
                    Current->EmissiveTexture.Path = MakePath(BaseDir, LastToken(Line));
                }
                else if (Keyword == "map_Bump" || Keyword == "bump" || Keyword == "norm" || Keyword == "map_bump")
                {
                    Current->NormalTexture.Path = MakePath(BaseDir, LastToken(Line));
                }
            }
        }

        bool ReadTextFile(const std::filesystem::path& Path, std::string& Out)
        {
            std::ifstream File(Path, std::ios::binary);
            if (!File)
            {
                return false;
            }
            std::ostringstream Stream;
            Stream << File.rdbuf();
            Out = Stream.str();
            return true;
        }
    }

    bool Gltf::Open(const std::filesystem::path& Path, FFile& Out, FString& OutError)
    {
        const std::string PathUtf8 = PathToString(Path).ToStdString();
        // cgltf abre los archivos con fopen, que en Windows no entiende UTF-8 en la ruta. Leemos
        // nosotros el archivo (ruta UTF-16) y le pasamos los bytes; los búferes externos los
        // resuelve cgltf relativos al .gltf (rutas ASCII en la práctica).
        if (!ReadTextFile(Path, Out.Bytes))
        {
            OutError = FormatText(FARO_TEXT("Assets", "MallaNoEsta", "No se encuentra la malla «{}»."), PathToString(Path));
            return false;
        }
        cgltf_data* Data = nullptr;
        cgltf_result Result = cgltf_parse(&Out.Options, Out.Bytes.data(), Out.Bytes.size(), &Data);
        Out.Data.reset(Data);
        if (Result == cgltf_result_success)
        {
            Result = cgltf_load_buffers(&Out.Options, Data, PathUtf8.c_str());
        }
        if (Result == cgltf_result_success)
        {
            Result = cgltf_validate(Data);
        }
        if (Result != cgltf_result_success)
        {
            OutError = FString::Printf("«{}»: {}.", PathToString(Path.filename()), DescribeGltfResult(Result));
            return false;
        }
        return true;
    }

    void Gltf::ReadMaterials(const FFile& File, const std::filesystem::path& BaseDir, TArray<FMeshMaterialDesc>& Out)
    {
        for (cgltf_size Index = 0; Index < File.Data->materials_count; ++Index)
        {
            FMeshMaterialDesc Desc;
            ReadGltfMaterial(File.Options, File.Data->materials[Index], BaseDir, Desc);
            Out.push_back(std::move(Desc));
        }
    }

    bool Gltf::AppendPrimitive(FContext& Context, const cgltf_primitive& Primitive, const float (&M)[16])
    {
        if (Primitive.type != cgltf_primitive_type_triangles)
        {
            return true; // puntos y líneas no son superficies: se ignoran sin error
        }
        if (Primitive.has_draco_mesh_compression)
        {
            Context.Error = FARO_TEXT("Assets", "MallaDraco", "La malla usa compresión Draco, que no se admite.").ToString();
            return false;
        }
        const cgltf_accessor* Positions = nullptr;
        const cgltf_accessor* Normals = nullptr;
        const cgltf_accessor* Tangents = nullptr;
        const cgltf_accessor* TexCoords = nullptr;
        const cgltf_accessor* Joints = nullptr;
        const cgltf_accessor* Weights = nullptr;
        for (cgltf_size Index = 0; Index < Primitive.attributes_count; ++Index)
        {
            const cgltf_attribute& Attribute = Primitive.attributes[Index];
            switch (Attribute.type)
            {
            case cgltf_attribute_type_position:
                Positions = Attribute.data;
                break;
            case cgltf_attribute_type_normal:
                Normals = Attribute.data;
                break;
            case cgltf_attribute_type_tangent:
                Tangents = Attribute.data;
                break;
            case cgltf_attribute_type_texcoord:
                if (Attribute.index == 0)
                {
                    TexCoords = Attribute.data;
                }
                break;
            case cgltf_attribute_type_joints:
                if (Attribute.index == 0)
                {
                    Joints = Attribute.data;
                }
                break;
            case cgltf_attribute_type_weights:
                if (Attribute.index == 0)
                {
                    Weights = Attribute.data;
                }
                break;
            default:
                break;
            }
        }
        if (Positions == nullptr || Positions->count == 0)
        {
            return true;
        }
        FMeshData& Out = *Context.Out;
        const uint32 FirstVertex = static_cast<uint32>(Out.Vertices.size());
        const uint32 FirstIndex = static_cast<uint32>(Out.Indices.size());

        // Matriz de normales = inversa traspuesta de la parte 3×3 = cofactores / determinante.
        // Así una escala no uniforme no "tumba" las normales. El signo del determinante se
        // conserva: si el nodo refleja la malla, la normal debe seguir apuntando hacia fuera.
        const float A = M[0], B = M[4], C = M[8], D = M[1], E = M[5], F = M[9], G = M[2], H = M[6], I = M[10];
        const float Cof[9] = {E * I - F * H, -(D * I - F * G), D * H - E * G, -(B * I - C * H), A * I - C * G,
                              -(A * H - B * G), B * F - C * E, -(A * F - C * D), A * E - B * D};
        const float Det = A * Cof[0] + B * Cof[1] + C * Cof[2];
        const float NormalSign = Det < 0.0f ? -1.0f : 1.0f;

        for (cgltf_size Index = 0; Index < Positions->count; ++Index)
        {
            FMeshVertex Vertex = {};
            float P[3] = {};
            cgltf_accessor_read_float(Positions, Index, P, 3);
            const float WX = M[0] * P[0] + M[4] * P[1] + M[8] * P[2] + M[12];
            const float WY = M[1] * P[0] + M[5] * P[1] + M[9] * P[2] + M[13];
            const float WZ = M[2] * P[0] + M[6] * P[1] + M[10] * P[2] + M[14];
            StorePosition(Vertex, ConvertRightHandedYUp(WX, WY, WZ) * Context.Scale);
            if (Normals != nullptr)
            {
                float N[3] = {};
                cgltf_accessor_read_float(Normals, Index, N, 3);
                const float NX = (Cof[0] * N[0] + Cof[3] * N[1] + Cof[6] * N[2]) * NormalSign;
                const float NY = (Cof[1] * N[0] + Cof[4] * N[1] + Cof[7] * N[2]) * NormalSign;
                const float NZ = (Cof[2] * N[0] + Cof[5] * N[1] + Cof[8] * N[2]) * NormalSign;
                StoreNormal(Vertex, ConvertRightHandedYUp(NX, NY, NZ).GetSafeNormal());
            }
            if (Tangents != nullptr)
            {
                float T[4] = {0, 0, 0, 1};
                cgltf_accessor_read_float(Tangents, Index, T, 4);
                const FVector3 Tangent =
                    ConvertRightHandedYUp(M[0] * T[0] + M[4] * T[1] + M[8] * T[2], M[1] * T[0] + M[5] * T[1] + M[9] * T[2],
                                          M[2] * T[0] + M[6] * T[1] + M[10] * T[2])
                        .GetSafeNormal();
                Vertex.Tangent[0] = Tangent.X;
                Vertex.Tangent[1] = Tangent.Y;
                Vertex.Tangent[2] = Tangent.Z;
                // La conversión de ejes es una reflexión: invierte el sentido de N × T (MeshData.h).
                Vertex.Tangent[3] = (T[3] < 0.0f ? -1.0f : 1.0f) * -NormalSign;
            }
            if (TexCoords != nullptr)
            {
                // glTF y Direct3D comparten el origen de UV (arriba a la izquierda): sin cambios.
                cgltf_accessor_read_float(TexCoords, Index, Vertex.UV, 2);
            }
            Out.Vertices.push_back(Vertex);
            if (Context.bSkinned)
            {
                FSkinVertex Skin;
                if (!ReadSkinVertex(Context, Joints, Weights, Index, Skin))
                {
                    return false;
                }
                Out.Skin.push_back(Skin);
            }
        }

        const cgltf_size IndexCount = Primitive.indices != nullptr ? Primitive.indices->count : Positions->count;
        for (cgltf_size Tri = 0; Tri + 2 < IndexCount; Tri += 3)
        {
            uint32 Corner[3];
            for (int K = 0; K < 3; ++K)
            {
                const cgltf_size Raw = Primitive.indices != nullptr ? cgltf_accessor_read_index(Primitive.indices, Tri + K) : Tri + K;
                if (Raw >= Positions->count)
                {
                    Context.Error = FARO_TEXT("Assets", "MallaIndice", "Un índice de la malla está fuera de rango.").ToString();
                    return false;
                }
                Corner[K] = FirstVertex + static_cast<uint32>(Raw);
            }
            // glTF: con determinante positivo los triángulos del archivo son antihorarios y con
            // negativo horarios, de modo que en el mundo (tras la matriz del nodo) siempre son
            // antihorarios. El motor quiere horarios (ver MeshData.h): se invierte siempre.
            std::swap(Corner[1], Corner[2]);
            Out.Indices.insert(Out.Indices.end(), {Corner[0], Corner[1], Corner[2]});
        }

        if (Normals == nullptr)
        {
            Out.ComputeNormals(FirstVertex);
        }
        if (Tangents == nullptr)
        {
            Out.ComputeTangents(FirstVertex);
        }
        FMeshSection Section;
        Section.FirstIndex = FirstIndex;
        Section.IndexCount = static_cast<uint32>(Out.Indices.size()) - FirstIndex;
        Section.MaterialIndex = Primitive.material != nullptr ? static_cast<int32>(Primitive.material - Context.Data->materials) : -1;
        if (Section.IndexCount > 0)
        {
            Out.Sections.push_back(Section);
        }
        return true;
    }

    bool ImportGltf(const std::filesystem::path& Path, FMeshData& Out, FString& OutError, const FMeshImportOptions& Options)
    {
        Out = {};
        Gltf::FFile File;
        if (!Gltf::Open(Path, File, OutError))
        {
            return false;
        }
        const cgltf_data* const Data = File.Data.get();

        Out.Name = FString(Path.stem().u8string());
        Gltf::ReadMaterials(File, Path.parent_path(), Out.Materials);

        Gltf::FContext Context;
        Context.Data = Data;
        Context.Out = &Out;
        Context.Scale = Options.UnitScale;
        bool bOk = true;
        const cgltf_scene* Scene = Data->scene != nullptr ? Data->scene : (Data->scenes_count > 0 ? &Data->scenes[0] : nullptr);
        if (Scene != nullptr)
        {
            for (cgltf_size Index = 0; Index < Scene->nodes_count && bOk; ++Index)
            {
                bOk = AppendNode(Context, *Scene->nodes[Index], 0);
            }
        }
        else
        {
            // Sin escena: cada malla tal cual, sin transformación (glTF lo permite en bibliotecas).
            const float Identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            for (cgltf_size Mesh = 0; Mesh < Data->meshes_count && bOk; ++Mesh)
            {
                for (cgltf_size Index = 0; Index < Data->meshes[Mesh].primitives_count && bOk; ++Index)
                {
                    bOk = Gltf::AppendPrimitive(Context, Data->meshes[Mesh].primitives[Index], Identity);
                }
            }
        }
        if (!bOk)
        {
            OutError = FString::Printf("«{}»: {}", PathToString(Path.filename()), Context.Error);
            Out = {};
            return false;
        }
        Out.ComputeBounds();
        if (!Out.Validate(OutError))
        {
            OutError = FString::Printf("«{}»: {}", PathToString(Path.filename()), OutError);
            Out = {};
            return false;
        }
        FARO_LOG(LogRenderer, Log, "Malla «{}» importada: {} vértices, {} triángulos, {} secciones, {} materiales.", Out.Name,
                 Out.Vertices.size(), Out.GetTriangleCount(), Out.Sections.size(), Out.Materials.size());
        return true;
    }

    bool ImportObj(const std::filesystem::path& Path, FMeshData& Out, FString& OutError, const FMeshImportOptions& Options)
    {
        std::string Text;
        if (!ReadTextFile(Path, Text))
        {
            OutError = FormatText(FARO_TEXT("Assets", "MallaNoEsta", "No se encuentra la malla «{}»."), PathToString(Path));
            return false;
        }
        if (!ImportObjFromText(Text, Path.parent_path(), Out, OutError, Options))
        {
            OutError = FString::Printf("«{}»: {}", PathToString(Path.filename()), OutError);
            return false;
        }
        Out.Name = FString(Path.stem().u8string());
        return true;
    }

    bool ImportObjFromText(std::string_view Text, const std::filesystem::path& BaseDir, FMeshData& Out, FString& OutError,
                           const FMeshImportOptions& Options)
    {
        Out = {};
        Out.Name = FString("OBJ");
        std::vector<FVector3> Positions;
        std::vector<FVector2> TexCoords;
        std::vector<FVector3> Normals;
        // Un vértice de OBJ es la terna (posición, UV, normal): solo se duplica si cambia alguna.
        std::map<std::tuple<int64, int64, int64>, uint32> VertexCache;
        // Triángulos agrupados por material, en orden de aparición, para emitir una sección por material.
        std::vector<std::vector<uint32>> IndicesByMaterial(1); // [0] = sin material
        std::map<FString, int32> MaterialLookup;
        size_t CurrentGroup = 0;
        bool bAnyMissingNormal = false;
        uint32 LineNumber = 0;

        const auto Resolve = [](int64 Index, size_t Count) -> int64 {
            // OBJ cuenta desde 1; los negativos cuentan hacia atrás desde el último definido.
            if (Index > 0)
            {
                return Index - 1 < static_cast<int64>(Count) ? Index - 1 : -2;
            }
            if (Index < 0)
            {
                return static_cast<int64>(Count) + Index >= 0 ? static_cast<int64>(Count) + Index : -2;
            }
            return -1; // ausente
        };

        while (!Text.empty())
        {
            ++LineNumber;
            const size_t LineEnd = Text.find('\n');
            std::string_view Line = Text.substr(0, LineEnd);
            Text.remove_prefix(LineEnd == std::string_view::npos ? Text.size() : LineEnd + 1);
            const size_t Comment = Line.find('#');
            if (Comment != std::string_view::npos)
            {
                Line = Line.substr(0, Comment);
            }
            const std::string_view Keyword = NextToken(Line);
            if (Keyword.empty())
            {
                continue;
            }
            if (Keyword == "v" || Keyword == "vn")
            {
                float V[3] = {};
                for (float& Component : V)
                {
                    if (!ParseFloat(NextToken(Line), Component))
                    {
                        OutError = FormatText(FARO_TEXT("Assets", "MallaNumero", "Línea {}: número no válido."), LineNumber);
                        return false;
                    }
                }
                const FVector3 Converted = ConvertRightHandedYUp(V[0], V[1], V[2]);
                if (Keyword == "v")
                {
                    Positions.push_back(Converted * Options.UnitScale);
                }
                else
                {
                    Normals.push_back(Converted.GetSafeNormal());
                }
            }
            else if (Keyword == "vt")
            {
                float U = 0.0f;
                float V = 0.0f;
                ParseFloat(NextToken(Line), U);
                ParseFloat(NextToken(Line), V);
                // OBJ pone el origen de V abajo; Direct3D, arriba.
                TexCoords.push_back({U, 1.0f - V});
            }
            else if (Keyword == "f")
            {
                std::vector<uint32> Polygon;
                for (std::string_view Corner = NextToken(Line); !Corner.empty(); Corner = NextToken(Line))
                {
                    int64 Raw[3] = {0, 0, 0}; // v/vt/vn
                    for (int Part = 0; Part < 3 && !Corner.empty(); ++Part)
                    {
                        const size_t Slash = Corner.find('/');
                        const std::string_view Piece = Corner.substr(0, Slash);
                        if (!Piece.empty() && !ParseInt(Piece, Raw[Part]))
                        {
                            OutError = FormatText(FARO_TEXT("Assets", "MallaCaraIndice", "Línea {}: índice de cara no válido."), LineNumber);
                            return false;
                        }
                        Corner = Slash == std::string_view::npos ? std::string_view{} : Corner.substr(Slash + 1);
                    }
                    const int64 P = Resolve(Raw[0], Positions.size());
                    const int64 T = Resolve(Raw[1], TexCoords.size());
                    const int64 N = Resolve(Raw[2], Normals.size());
                    if (P < 0 || T == -2 || N == -2)
                    {
                        OutError = FormatText(FARO_TEXT("Assets", "MallaCaraVertice", "Línea {}: la cara usa un vértice que no existe."), LineNumber);
                        return false;
                    }
                    const auto Key = std::make_tuple(P, T, N);
                    auto Found = VertexCache.find(Key);
                    if (Found == VertexCache.end())
                    {
                        FMeshVertex Vertex = {};
                        StorePosition(Vertex, Positions[static_cast<size_t>(P)]);
                        if (T >= 0)
                        {
                            Vertex.UV[0] = TexCoords[static_cast<size_t>(T)].X;
                            Vertex.UV[1] = TexCoords[static_cast<size_t>(T)].Y;
                        }
                        if (N >= 0)
                        {
                            StoreNormal(Vertex, Normals[static_cast<size_t>(N)]);
                        }
                        else
                        {
                            bAnyMissingNormal = true;
                        }
                        Found = VertexCache.emplace(Key, static_cast<uint32>(Out.Vertices.size())).first;
                        Out.Vertices.push_back(Vertex);
                    }
                    Polygon.push_back(Found->second);
                }
                if (Polygon.size() < 3)
                {
                    OutError = FormatText(FARO_TEXT("Assets", "MallaCaraCorta", "Línea {}: una cara necesita al menos 3 vértices."), LineNumber);
                    return false;
                }
                // Abanico (0,1,2), (0,2,3)… para polígonos convexos, lo habitual en OBJ. OBJ es
                // antihorario como glTF: se invierte cada triángulo a horario (ver MeshData.h).
                for (size_t K = 1; K + 1 < Polygon.size(); ++K)
                {
                    IndicesByMaterial[CurrentGroup].insert(IndicesByMaterial[CurrentGroup].end(), {Polygon[0], Polygon[K + 1], Polygon[K]});
                }
            }
            else if (Keyword == "mtllib")
            {
                std::string MtlText;
                if (ReadTextFile(MakePath(BaseDir, Trim(Line)), MtlText))
                {
                    ParseMtl(MtlText, BaseDir, Out.Materials);
                }
                else
                {
                    FARO_LOG(LogRenderer, Warning, "No se encuentra la biblioteca de materiales «{}»; se usa el material por defecto.",
                             FString(Trim(Line)));
                }
            }
            else if (Keyword == "usemtl")
            {
                const FString Name(Trim(Line));
                const auto Found = MaterialLookup.find(Name);
                if (Found != MaterialLookup.end())
                {
                    CurrentGroup = static_cast<size_t>(Found->second);
                }
                else
                {
                    CurrentGroup = IndicesByMaterial.size();
                    IndicesByMaterial.emplace_back();
                    MaterialLookup.emplace(Name, static_cast<int32>(CurrentGroup));
                }
            }
            // o, g, s, l y demás órdenes no afectan a la geometría que importamos.
        }

        // Secciones: una por grupo no vacío, con el material que corresponde a su nombre.
        std::vector<int32> GroupMaterial(IndicesByMaterial.size(), -1);
        for (const auto& [Name, Group] : MaterialLookup)
        {
            for (size_t Index = 0; Index < Out.Materials.size(); ++Index)
            {
                if (Out.Materials[Index].Name == Name)
                {
                    GroupMaterial[static_cast<size_t>(Group)] = static_cast<int32>(Index);
                }
            }
            if (GroupMaterial[static_cast<size_t>(Group)] < 0)
            {
                FARO_LOG(LogRenderer, Warning, "El material «{}» no está en la biblioteca; se usa el de por defecto.", Name);
            }
        }
        for (size_t Group = 0; Group < IndicesByMaterial.size(); ++Group)
        {
            if (IndicesByMaterial[Group].empty())
            {
                continue;
            }
            FMeshSection Section;
            Section.FirstIndex = static_cast<uint32>(Out.Indices.size());
            Section.IndexCount = static_cast<uint32>(IndicesByMaterial[Group].size());
            Section.MaterialIndex = GroupMaterial[Group];
            Out.Indices.insert(Out.Indices.end(), IndicesByMaterial[Group].begin(), IndicesByMaterial[Group].end());
            Out.Sections.push_back(Section);
        }
        // Si a algún vértice le falta la normal, se recalculan todas (mezclar daría costuras).
        if (bAnyMissingNormal)
        {
            Out.ComputeNormals();
        }
        Out.ComputeTangents();
        Out.ComputeBounds();
        return Out.Validate(OutError);
    }
}
