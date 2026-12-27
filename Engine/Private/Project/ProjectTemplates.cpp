// ProjectTemplates.cpp — ver ProjectTemplates.h.
//
// Medidas del personaje que condicionan los niveles: mide 180 cm y 35 de radio, sube solo escalones de 45 cm, salta algo
// más de un metro de alto y, corriendo, unos cuatro de largo.
#include "Project/ProjectTemplates.h"

#include "Components/AudioComponent.h"
#include "Components/ShapeComponents.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "Project/ProjectActors.h"

namespace Faro
{
    namespace
    {
        // Un bloque: el cubo de un metro estirado, con su colisión colgando para que lo siga al moverlo o cambiarlo de tamaño.
        // La etiqueta es lo que se dice al chocar con él.
        void AddBlock(UWorld& World, const char* Name, const FText& Label, const FVector3& Center, const FVector3& Size,
                      const FRotator& Rotation = FRotator::Zero)
        {
            AActor* const Actor = World.SpawnActorDeferred(AActor::StaticClass(), Center, Rotation, {.Name = Name});
            Actor->ActorLabel = Label.ToString();
            Actor->Scale = Size * 0.01f;
            auto* const Mesh = Actor->CreateDefaultSubobject<UStaticMeshComponent>("Malla");
            Mesh->SetMeshPath("Meshes/Cubo.gltf");
            Actor->SetRootComponent(Mesh);
            auto* const Box = Actor->CreateDefaultSubobject<UBoxComponent>("Colision");
            Box->AttachToComponent(Mesh);
            Box->BoxExtent = FVector3(50.0f, 50.0f, 50.0f);
            World.FinishSpawning(Actor);
        }

        void AddStart(UWorld& World, const FVector3& Location, float Yaw = 0.0f)
        {
            World.SpawnActor<APlayerStart>(Location, FRotator(0.0f, Yaw, 0.0f), {.Name = "InicioJugador"})->ActorLabel =
                FARO_TEXT("Proyecto", "ActorInicio", "inicio del jugador").ToString();
        }

        // Cada baliza con su tono: se reconocen sin preguntar.
        void AddGoal(UWorld& World, int32 Order, const FText& Label, const FVector3& Location)
        {
            constexpr float Tones[] = {880.0f, 659.26f, 554.37f, 440.0f};
            AGoalPoint* const Goal = World.SpawnActorDeferred<AGoalPoint>(Location, FRotator::Zero, {.Name = FName(FString::Printf("Baliza_{}", Order))});
            Goal->ActorLabel = Label.ToString();
            Goal->Order = Order;
            Goal->GetBeacon()->ToneFrequency = Tones[static_cast<size_t>(Order - 1) % std::size(Tones)];
            World.FinishSpawning(Goal);
        }

        ALevelRules& AddRules(UWorld& World, EGameView View)
        {
            ALevelRules* const Rules = World.SpawnActor<ALevelRules>(FVector3::Zero, FRotator::Zero, {.Name = "Reglas"});
            Rules->ActorLabel = FARO_TEXT("Proyecto", "ActorReglas", "reglas del nivel").ToString();
            Rules->View = View;
            return *Rules;
        }

        void BuildEmpty(UWorld& World)
        {
            AddRules(World, EGameView::ThirdPerson);
            AddStart(World, FVector3::Zero);
        }

        void BuildThirdPerson(UWorld& World)
        {
            ALevelRules& Rules = AddRules(World, EGameView::ThirdPerson);
            Rules.WalkableHalfExtent = 1500.0f;
            Rules.IntroText = FARO_TEXT("Proyecto", "IntroTercera",
                                        "Visita las tres balizas. La que toca es la que pita. Avanza con W, el botón izquierdo del ratón o la "
                                        "palanca izquierda, y gira con las flechas, el ratón o la palanca derecha. F7 o LB dicen dónde está la "
                                        "baliza, y F8 o cruceta arriba, qué hay alrededor; con el ratón, en el menú de la ventana. El menú del "
                                        "juego, con Escape o Start, repite las instrucciones.").ToString();
            Rules.WinText = FARO_TEXT("Proyecto", "FinTercera", "Has visitado las tres balizas. ¡Bien hecho!").ToString();
            AddStart(World, FVector3::Zero);

            const FText Stairs = FARO_TEXT("Proyecto", "ActorEscalera", "escalera");
            constexpr const char* Steps[] = {"Peldano_1", "Peldano_2", "Peldano_3", "Peldano_4"};
            for (int32 Index = 0; Index < 4; ++Index)
            {
                const float Height = 20.0f * static_cast<float>(Index + 1);
                AddBlock(World, Steps[Index], Stairs, {345.0f + 30.0f * static_cast<float>(Index), 500.0f, Height * 0.5f}, {30.0f, 200.0f, Height});
            }
            AddBlock(World, "Plataforma", FARO_TEXT("Proyecto", "ActorPlataforma", "plataforma"), {600.0f, 500.0f, 50.0f}, {300.0f, 200.0f, 100.0f});
            // Veinte grados: el borde de arriba toca la plataforma y el de abajo, el suelo.
            AddBlock(World, "Rampa", FARO_TEXT("Proyecto", "ActorRampa", "rampa"), {885.7f, 500.0f, 45.3f}, {292.4f, 200.0f, 10.0f}, FRotator(-20.0f, 0.0f, 0.0f));
            AddBlock(World, "Pared", FARO_TEXT("Proyecto", "ActorPared", "pared"), {-500.0f, -300.0f, 125.0f}, {40.0f, 500.0f, 250.0f});

            AddGoal(World, 1, FARO_TEXT("Proyecto", "BalizaCampo", "baliza del campo"), {900.0f, -300.0f, 0.0f});
            AddGoal(World, 2, FARO_TEXT("Proyecto", "BalizaPlataforma", "baliza de la plataforma"), {600.0f, 500.0f, 100.0f});
            AddGoal(World, 3, FARO_TEXT("Proyecto", "BalizaPared", "baliza de detrás de la pared"), {-900.0f, -300.0f, 0.0f});
        }

        void BuildFirstPerson(UWorld& World)
        {
            ALevelRules& Rules = AddRules(World, EGameView::FirstPerson);
            Rules.IntroText = FARO_TEXT("Proyecto", "IntroPrimera",
                                        "Hay dos salas unidas por una puerta. Visita las tres balizas: la que toca es la que pita. Avanza con W, "
                                        "el botón izquierdo del ratón o la palanca izquierda, y gira con las flechas, el ratón o la palanca "
                                        "derecha. F7 o LB dicen dónde está la baliza, y F8 o cruceta arriba, qué hay alrededor; con el ratón, en "
                                        "el menú de la ventana. El menú del juego, con Escape o Start, repite las instrucciones.").ToString();
            Rules.WinText = FARO_TEXT("Proyecto", "FinPrimera", "Has recorrido las dos salas. ¡Bien hecho!").ToString();
            AddStart(World, FVector3::Zero);

            // Dos salas de diez metros, una detrás de otra. La puerta mide dos de ancho.
            const FText Wall = FARO_TEXT("Proyecto", "ActorPared", "pared");
            const FText Door = FARO_TEXT("Proyecto", "ActorMarco", "pared junto a la puerta");
            AddBlock(World, "ParedSur", Wall, {-510.0f, 0.0f, 150.0f}, {20.0f, 1040.0f, 300.0f});
            AddBlock(World, "ParedNorte", Wall, {1510.0f, 0.0f, 150.0f}, {20.0f, 1040.0f, 300.0f});
            AddBlock(World, "ParedOeste", Wall, {500.0f, -510.0f, 150.0f}, {2000.0f, 20.0f, 300.0f});
            AddBlock(World, "ParedEste", Wall, {500.0f, 510.0f, 150.0f}, {2000.0f, 20.0f, 300.0f});
            AddBlock(World, "MarcoIzquierdo", Door, {500.0f, -300.0f, 150.0f}, {20.0f, 400.0f, 300.0f});
            AddBlock(World, "MarcoDerecho", Door, {500.0f, 300.0f, 150.0f}, {20.0f, 400.0f, 300.0f});
            AddBlock(World, "Dintel", FARO_TEXT("Proyecto", "ActorDintel", "dintel de la puerta"), {500.0f, 0.0f, 270.0f}, {20.0f, 200.0f, 60.0f});
            AddBlock(World, "Mesa", FARO_TEXT("Proyecto", "ActorMesa", "mesa"), {1000.0f, 0.0f, 45.0f}, {120.0f, 250.0f, 90.0f});

            AddGoal(World, 1, FARO_TEXT("Proyecto", "BalizaPrimeraSala", "baliza de la primera sala"), {250.0f, 350.0f, 0.0f});
            AddGoal(World, 2, FARO_TEXT("Proyecto", "BalizaSegundaSala", "baliza de la segunda sala"), {800.0f, -350.0f, 0.0f});
            AddGoal(World, 3, FARO_TEXT("Proyecto", "BalizaFondo", "baliza del fondo"), {1350.0f, 0.0f, 0.0f});
        }

        // Todo a lo largo del eje Y, con el suelo de las plataformas dos metros por encima del cero: en el editor, los fosos
        // se distinguen del suelo gris de la vista.
        void BuildPlatformer(UWorld& World)
        {
            ALevelRules& Rules = AddRules(World, EGameView::SideScroller);
            Rules.bGroundPlane = false;
            Rules.FallHeight = -100.0f;
            Rules.IntroText = FARO_TEXT("Proyecto", "IntroPlataformas",
                                        "Avanza hacia la derecha hasta la meta. Al llegar a un foso te paras y se avisa: salta sin dejar de "
                                        "avanzar. Anda con A y D, la palanca izquierda o el botón izquierdo del ratón, que va hacia donde miras; "
                                        "mover el ratón a un lado te gira. Salta con la barra espaciadora, el botón derecho del ratón o el botón A "
                                        "del mando. F7 o LB dicen dónde está la baliza, y F8 o cruceta arriba, qué hay alrededor; con el ratón, en "
                                        "el menú de la ventana. El menú del juego, con Escape o Start, repite las instrucciones.").ToString();
            Rules.WinText = FARO_TEXT("Proyecto", "FinPlataformas", "¡Has llegado a la meta!").ToString();
            AddStart(World, {0.0f, 0.0f, 200.0f}, 90.0f);

            const FText Platform = FARO_TEXT("Proyecto", "ActorPlataforma", "plataforma");
            const auto AddPlatform = [&](const char* Name, const FText& Label, float From, float To, float Top)
            { AddBlock(World, Name, Label, {0.0f, (From + To) * 0.5f, Top * 0.5f}, {300.0f, To - From, Top}); };
            AddPlatform("Plataforma_1", Platform, -300.0f, 600.0f, 200.0f);
            AddPlatform("Plataforma_2", Platform, 750.0f, 1400.0f, 200.0f);
            AddPlatform("Plataforma_3", Platform, 1400.0f, 1800.0f, 240.0f);
            AddPlatform("Plataforma_4", FARO_TEXT("Proyecto", "ActorEscalonAlto", "escalón alto, se sube saltando"), 1800.0f, 2400.0f, 320.0f);
            AddPlatform("Plataforma_5", Platform, 2600.0f, 3400.0f, 240.0f);
            const FText End = FARO_TEXT("Proyecto", "ActorFinNivel", "fin del nivel");
            AddPlatform("MuroIzquierdo", End, -340.0f, -300.0f, 700.0f);
            AddPlatform("MuroDerecho", End, 3400.0f, 3440.0f, 740.0f);

            AddGoal(World, 1, FARO_TEXT("Proyecto", "BalizaMitad", "baliza del primer foso"), {0.0f, 1100.0f, 200.0f});
            AddGoal(World, 2, FARO_TEXT("Proyecto", "BalizaAlta", "baliza de la plataforma alta"), {0.0f, 2100.0f, 320.0f});
            AddGoal(World, 3, FARO_TEXT("Proyecto", "BalizaMeta", "meta"), {0.0f, 3200.0f, 240.0f});
        }

        // Un patio cerrado de 24 metros. Entre una baliza y la siguiente siempre hay algo que rodear: el oído dice adónde ir
        // y el sonar, por dónde. Cada obstáculo tiene su nombre, para hacerse un mapa.
        void BuildAudioGame(UWorld& World)
        {
            ALevelRules& Rules = AddRules(World, EGameView::FirstPerson);
            Rules.IntroText = FARO_TEXT("Proyecto", "IntroAudio",
                                        "Estás en un patio con cuatro balizas. Ve hacia la que pita: si suena a un lado, gira hasta tenerla "
                                        "delante, y avanza. Avanza con W, el botón izquierdo del ratón o la palanca izquierda, y gira con las "
                                        "flechas, el ratón o la palanca derecha. F7 o LB dicen dónde está la baliza, y F8 o cruceta arriba, qué "
                                        "hay alrededor; con el ratón, en el menú de la ventana. El menú del juego, con Escape o Start, repite las "
                                        "instrucciones. Con auriculares se oye mejor.").ToString();
            Rules.WinText = FARO_TEXT("Proyecto", "FinAudio", "Has encontrado la salida del patio. ¡Has ganado!").ToString();
            AddStart(World, FVector3::Zero);

            const FText Wall = FARO_TEXT("Proyecto", "ActorTapia", "tapia del patio");
            AddBlock(World, "TapiaNorte", Wall, {1210.0f, 0.0f, 150.0f}, {20.0f, 2440.0f, 300.0f});
            AddBlock(World, "TapiaSur", Wall, {-1210.0f, 0.0f, 150.0f}, {20.0f, 2440.0f, 300.0f});
            AddBlock(World, "TapiaEste", Wall, {0.0f, 1210.0f, 150.0f}, {2400.0f, 20.0f, 300.0f});
            AddBlock(World, "TapiaOeste", Wall, {0.0f, -1210.0f, 150.0f}, {2400.0f, 20.0f, 300.0f});
            AddBlock(World, "Seto", FARO_TEXT("Proyecto", "ActorSeto", "seto"), {500.0f, 0.0f, 100.0f}, {60.0f, 500.0f, 200.0f});
            AddBlock(World, "Fuente", FARO_TEXT("Proyecto", "ActorFuente", "fuente"), {900.0f, -450.0f, 60.0f}, {250.0f, 250.0f, 120.0f});
            AddBlock(World, "Carro", FARO_TEXT("Proyecto", "ActorCarro", "carro"), {0.0f, -900.0f, 80.0f}, {300.0f, 200.0f, 160.0f});
            AddBlock(World, "Lena", FARO_TEXT("Proyecto", "ActorLena", "montón de leña"), {-900.0f, 0.0f, 75.0f}, {400.0f, 150.0f, 150.0f});

            AddGoal(World, 1, FARO_TEXT("Proyecto", "BalizaSeto", "baliza de detrás del seto"), {900.0f, 0.0f, 0.0f});
            AddGoal(World, 2, FARO_TEXT("Proyecto", "BalizaFuente", "baliza de la fuente"), {900.0f, -900.0f, 0.0f});
            AddGoal(World, 3, FARO_TEXT("Proyecto", "BalizaCarro", "baliza del carro"), {-900.0f, -900.0f, 0.0f});
            AddGoal(World, 4, FARO_TEXT("Proyecto", "BalizaSalida", "salida"), {-900.0f, 900.0f, 0.0f});
        }
    }

    bool BuildTemplateLevel(EProjectTemplate Template, FJsonValue& Out)
    {
        UWorld* const World = UWorld::CreateWorld("Plantilla"); // no juega: solo se guarda
        if (World == nullptr)
        {
            return false;
        }
        switch (Template)
        {
        case EProjectTemplate::Empty: BuildEmpty(*World); break;
        case EProjectTemplate::ThirdPerson: BuildThirdPerson(*World); break;
        case EProjectTemplate::FirstPerson: BuildFirstPerson(*World); break;
        case EProjectTemplate::Platformer2D: BuildPlatformer(*World); break;
        case EProjectTemplate::AudioGame: BuildAudioGame(*World); break;
        }
        Out = UWorld::SaveLevelToJson(*World->GetPersistentLevel());
        World->DestroyWorld();
        FGarbageCollector::Collect();
        return true;
    }
}
