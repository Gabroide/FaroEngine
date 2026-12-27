// MeshScene.h — escena con una malla estática, su material base y una cámara en órbita (04B).
//
// Sustituye a la escena de demostración de 04A en el viewport cuando hay una malla que mostrar.
// Dibuja cada sección con su material (FMaterialInstance → FMaterial) usando MeshPBR.hlsl.
// La malla puede girar sobre sí misma (plataforma giratoria) si la animación está permitida; con
// "reducir animaciones" o la pausa del usuario se queda quieta.
//
// Desde 04C: luces (sol con sombra, una puntual en la linterna y un foco), cielo, niebla y un
// suelo bajo la malla donde se ve la sombra. Orden de cada fotograma:
//   1. sombra: profundidad de la malla vista desde el sol (ShadowDepth.hlsl);
//   2. cielo de fondo (Sky.hlsl), sin profundidad;
//   3. suelo y malla con MeshPBR.hlsl leyendo el mapa de sombras.
// Con alto contraste no hay luces, sombras, cielo, niebla ni suelo: solo contornos o siluetas.
// Sin "cielo y niebla" (FSceneStyle::bSkyAndFog) tampoco hay suelo: fondo liso.
//
// Desde 05C también dibuja un mundo de juego sencillo: con INSTANCIAS (SetInstances) la malla se
// dibuja una vez por matriz de mundo, en lugar de en la plataforma giratoria, y con VISTA EXTERNA
// (SetExternalView) la cámara la da el juego (la de su personaje) y la órbita se ignora. El foco
// de la vista (el jugador) centra la sombra del sol, que así acompaña al jugador por el nivel.
// Es lo mínimo para ver el nivel de prueba; el renderizado de escenas completas (varias mallas,
// selección por distancia...) llegará con el editor de niveles.
#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>

#include "Camera.h"
#include "Containers/Array.h"
#include "DemoScene.h" // FSceneStyle
#include "Lighting.h"
#include "ShadowMap.h"
#include "StaticMesh.h"

namespace Faro::Renderer
{
    // Una copia de una malla con esqueleto, en una pose (13A).
    struct FSkinnedInstance
    {
        const FStaticMesh* Mesh = nullptr; // de AddMesh, con piel
        FMatrix44 World;
        TArray<FMatrix44> SkinMatrices; // FSkeletalMeshData::ComputeSkinMatrices
        bool bCastShadow = true;
    };

    class FMeshScene
    {
    public:
        FMeshScene() = default;
        ~FMeshScene() { Release(); }
        FMeshScene(const FMeshScene&) = delete;
        FMeshScene& operator=(const FMeshScene&) = delete;

        // CPU: importa la malla y encuadra la cámara. Se hace una vez (no depende del dispositivo).
        bool LoadMesh(const std::filesystem::path& Path, FString& OutError, const FMeshImportOptions& Options = {});
        bool LoadMesh(FMeshData&& Data, FString& OutError);
        // GPU: material base, malla, búferes de constantes y estados. Se repite tras perder el dispositivo.
        bool Initialize(FRenderDevice& Device, FShaderLibrary& Shaders);
        void Release() noexcept;
        [[nodiscard]] bool HasMesh() const noexcept { return Mesh.IsLoaded(); }
        [[nodiscard]] bool IsValid() const noexcept { return Mesh.IsGpuReady() && BaseMaterial.IsValid() && ObjectConstants.IsValid(); }
        // Sombra, cielo y suelo son opcionales: si su shader falta, la malla se dibuja igual.
        [[nodiscard]] bool HasShadows() const noexcept { return ShadowMap.IsValid() && ShadowProgram != nullptr; }

        void Tick(double DeltaSeconds, bool bAnimate);
        // Gpu (15A): si se da, separa en sus medidas las sombras del resto de la escena.
        void Render(ID3D11DeviceContext* Context, const FRenderTarget& Target, const FSceneStyle& Style, class FGpuProfiler* Gpu = nullptr);

        // Cámara.
        [[nodiscard]] FOrbitCamera& GetOrbit() noexcept { return Orbit; }
        [[nodiscard]] const FCamera& GetCamera() const noexcept { return Camera; }
        void SetProjection(ECameraProjection Projection) noexcept { Camera.Projection = Projection; }
        [[nodiscard]] ECameraProjection GetProjection() const noexcept { return Camera.Projection; }
        // Vuelve al encuadre inicial (mismo que tras cargar la malla).
        void ResetCamera() noexcept;
        // Coloca una vista predefinida (conserva la distancia y el objetivo).
        void SetViewPreset(EViewPreset Preset) noexcept;
        [[nodiscard]] EViewPreset GetViewPreset() const noexcept { return DetectViewPreset(Orbit, Camera.Projection); }

        // Luces. ResetLighting las coloca según el tamaño de la malla (lo hace LoadMesh).
        [[nodiscard]] FSceneLighting& GetLighting() noexcept { return Lighting; }
        [[nodiscard]] const FSceneLighting& GetLighting() const noexcept { return Lighting; }
        void ResetLighting() noexcept;
        // Matriz mundo → luz de la sombra del sol (esfera que cubre la malla y su sombra cercana).
        [[nodiscard]] FMatrix44 GetShadowMatrix() const noexcept;

        [[nodiscard]] float GetTurntableDegrees() const noexcept { return TurntableDegrees; }
        void SetTurntableDegrees(float Degrees) noexcept { TurntableDegrees = Degrees; }

        [[nodiscard]] const FStaticMesh& GetMesh() const noexcept { return Mesh; }
        [[nodiscard]] FStaticMesh& GetMesh() noexcept { return Mesh; }
        [[nodiscard]] FMaterial& GetBaseMaterial() noexcept { return BaseMaterial; }
        // Matriz de mundo actual (giro de la plataforma alrededor del centro de la malla).
        [[nodiscard]] FMatrix44 GetWorldMatrix() const noexcept;

        // --- Mundo de juego (05C, ver la cabecera) -------------------------------------------------
        // Focus: punto que sigue la vista (el jugador). FocusRadius: radio, en cm, que debe cubrir la
        // sombra alrededor del foco; 0 = la misma sombra que sin vista externa.
        void SetExternalView(const FCamera& InCamera, const FVector3& Focus, float FocusRadius) noexcept;
        void ClearExternalView() noexcept { bExternalView = false; }
        [[nodiscard]] bool HasExternalView() const noexcept { return bExternalView; }
        // Vacía: la malla única en su plataforma giratoria (comportamiento de 04B).
        // Meshes (08B): qué malla dibuja cada copia, en el mismo orden; nulo o sin elemento = la principal.
        void SetInstances(TArray<FMatrix44> InInstances, TArray<const FStaticMesh*> Meshes = {})
        {
            Instances = std::move(InInstances);
            InstanceMeshes = std::move(Meshes);
        }
        // ¿Se verá esta malla como FSkinnedInstance? No, si falta su shader, su piel o no está en la GPU. Hay que
        // preguntarlo antes de quitar lo que sustituye: una copia que no se puede dibujar es invisible.
        [[nodiscard]] bool CanDrawSkinned(const FStaticMesh* Skinned) const noexcept;
        // Se dibujan además de las anteriores, con su pose, su sombra y su contorno de alto contraste.
        void SetSkinnedInstances(TArray<FSkinnedInstance> InInstances) { SkinnedInstances = std::move(InInstances); }
        [[nodiscard]] const TArray<FSkinnedInstance>& GetSkinnedInstances() const noexcept { return SkinnedInstances; }
        [[nodiscard]] const FStaticMesh& GetInstanceMesh(size_t Index) const noexcept
        {
            const FStaticMesh* const Own = Index < InstanceMeshes.size() ? InstanceMeshes[Index] : nullptr;
            return Own != nullptr && Own->IsGpuReady() ? *Own : Mesh;
        }

        // --- Más mallas (08B) ----------------------------------------------------------------------
        // La escena es su dueña: las resube tras perder el dispositivo. Key la elige quien las añade (la
        // ruta). Añadir con una clave repetida sustituye la anterior. Los punteros valen hasta quitarla.
        const FStaticMesh* AddMesh(const std::string& Key, FMeshData&& Data, FString& OutError);
        [[nodiscard]] const FStaticMesh* FindMesh(const std::string& Key) const;
        void RemoveMesh(const std::string& Key);
        [[nodiscard]] const TArray<FMatrix44>& GetInstances() const noexcept { return Instances; }
        // true (editor, 06A): solo se dibujan las instancias; sin ninguna, no hay malla (nivel
        // vacío) en lugar de volver a la plataforma giratoria.
        void SetInstancesOnly(bool bOnly) noexcept { bInstancesOnly = bOnly; }
        // Esfera que debe cubrir la sombra del sol sin vista externa (editor: todo el nivel).
        // Radio <= 0: la de la malla, como en 04C.
        void SetShadowFocus(const FVector3& Center, float Radius) noexcept
        {
            ShadowFocusCenter = Center;
            ShadowFocusRadius = Radius;
            UpdateFog();
        }
        // Escala horizontal del suelo (1 = doce radios de la malla de lado).
        void SetGroundScale(float Scale) noexcept { GroundScale = Scale > 0.01f ? Scale : 0.01f; }
        // Sin él se ven los fosos de un nivel que no tiene suelo sin fin (14A).
        void SetGroundVisible(bool bVisible) noexcept { bGroundVisible = bVisible; }

    private:
        [[nodiscard]] float GetShadowRadius() const noexcept;
        // Una malla que hay que dibujar en este fotograma. Skin nulo = malla estática.
        struct FDrawItem
        {
            const FStaticMesh* Mesh = nullptr;
            const FMatrix44* World = nullptr;
            const FSkinnedInstance* Skin = nullptr;
        };
        void RenderShadow(ID3D11DeviceContext* Context, const TArray<FDrawItem>& Items, const FMatrix44& ShadowMatrix);
        // Fija los búferes de la malla, la variante del shader que le toca y, si tiene, su pose.
        void BindDrawItem(ID3D11DeviceContext* Context, const FDrawItem& Item, const FShaderProgram& Static, const FShaderProgram* Skinned);
        void RenderSky(ID3D11DeviceContext* Context, float Aspect);
        static void BindMeshBuffers(ID3D11DeviceContext* Context, const FStaticMesh& Drawn);

        FStaticMesh Mesh;
        FMaterial BaseMaterial;
        FGpuBuffer ObjectConstants;
        FGpuBuffer MaterialConstants;
        FSampler Sampler;
        FPipelineState SolidState;
        FPipelineState OutlineState; // contorno de alto contraste (caras traseras)
        FPipelineState GroundState;  // suelo: sin descarte de caras (se ve desde los dos lados)
        FPipelineState ShadowState;  // pasada de sombra con sesgo de profundidad
        FPipelineState SkyState;     // cielo: sin profundidad
        FGpuBuffer LightingConstants;
        FGpuBuffer ShadowConstants;
        FGpuBuffer SkyConstants;
        FGpuBuffer GroundVertices;
        FGpuBuffer GroundIndices;
        FShaderProgram* ShadowProgram = nullptr; // de la biblioteca de shaders
        FShaderProgram* SkyProgram = nullptr;
        FShaderProgram* SkinnedProgram = nullptr;
        FShaderProgram* SkinnedShadowProgram = nullptr;
        FGpuBuffer BoneConstants;
        FShadowMap ShadowMap;
        FSceneLighting Lighting;
        FOrbitCamera Orbit;
        FCamera Camera;
        float TurntableDegrees = 0.0f;
        bool bExternalView = false;
        FCamera ExternalCamera;
        FVector3 ExternalFocus;
        float ExternalFocusRadius = 0.0f;
        TArray<FMatrix44> Instances;
        TArray<const FStaticMesh*> InstanceMeshes;
        TArray<FSkinnedInstance> SkinnedInstances;
        std::map<std::string, std::unique_ptr<FStaticMesh>> ExtraMeshes;
        ID3D11Device* GpuDevice = nullptr; // nulo mientras no hay recursos de GPU
        bool bInstancesOnly = false;
        void UpdateFog() noexcept; // la niebla empieza más allá de lo que se mira
        FVector3 ShadowFocusCenter;
        float ShadowFocusRadius = 0.0f;
        float GroundScale = 1.0f;
        bool bGroundVisible = true;
    };
}
