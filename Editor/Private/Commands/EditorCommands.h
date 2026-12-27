// EditorCommands.h — registro central de Comandos del editor (etapa 03B).
//
// Principio 1 de accesibilidad: toda acción es un Comando con id, nombre, descripción, atajo y
// contexto. Menú, barra de herramientas, atajos de teclado y paleta (Ctrl+Mayús+P) salen de
// este registro: una única fuente. Así no puede haber una orden que solo exista en el menú
// (inalcanzable para quien no usa ratón) ni un atajo que no se vea en ningún sitio.
//
// Este archivo es lógica pura (sin ventanas): las pruebas lo compilan directamente. Las teclas
// se guardan como códigos de tecla virtual de Win32 porque es lo que llega en WM_KEYDOWN.
#pragma once

#include <functional>
#include <string_view>

#include "Containers/Array.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"
#include "String/Name.h"
#include "String/Text.h"

namespace Faro::Editor
{
    // Combinación de teclas: una tecla (código virtual) más modificadores.
    struct FKeyChord
    {
        static constexpr uint8 Control = 1;
        static constexpr uint8 Shift = 2;
        static constexpr uint8 Alt = 4;

        uint16 Key = 0;
        uint8 Modifiers = 0;

        [[nodiscard]] bool IsValid() const noexcept { return Key != 0; }
        [[nodiscard]] bool Has(uint8 Modifier) const noexcept { return (Modifiers & Modifier) != 0; }
        friend bool operator==(const FKeyChord&, const FKeyChord&) = default;

        // Texto para personas, en el idioma actual: "Ctrl+Mayús+P", "Alt+Mayús+Flecha derecha".
        [[nodiscard]] FString ToDisplayString() const;
        // Texto del archivo de configuración, independiente del idioma: "Ctrl+Shift+P".
        [[nodiscard]] FString ToConfigString() const;
        // Acepta el formato de configuración (sin distinguir mayúsculas; también "Control",
        // "Mayús", "Esc", "Intro"…). Una cadena vacía o "None" da un atajo vacío (desasignado).
        [[nodiscard]] static bool Parse(std::string_view Text, FKeyChord& Out);
    };

    // Atajos que no se pueden asignar porque romperían la navegación o la escritura: Tab, Intro,
    // flechas o letras sin Ctrl/Alt, Alt+letra (letras de acceso de los menús), F10 y Alt+F4
    // (Windows), Mayús+F10 y tecla Aplicación (menú contextual de cada control).
    [[nodiscard]] bool IsReservedChord(const FKeyChord& Chord);

    // Datos con los que se registra un comando.
    struct FCommandInfo
    {
        // Identificador estable (se usa en el JSON de atajos): "Archivo.Guardar".
        FName Id;
        // Texto de menú, con & delante de la letra de acceso: "&Guardar".
        FText Label;
        // Qué hace, en una frase. Lo leen la paleta, la ayuda y la barra de herramientas.
        FText Description;
        FKeyChord DefaultChord;
        // "Global" o el nombre de un panel ("Viewport", "Outliner"…): dónde vale el atajo.
        FName Context = FName("Global");
        // El atajo se repite al mantener la tecla (F6, redimensionar).
        bool bAllowRepeat = false;
        // En un cuadro de texto el atajo es del cuadro (Ctrl+Z deshace lo escrito).
        bool bTextInputPassThrough = false;
        // Atajo que resuelve Windows o el propio control (Alt+F4, Mayús+F10): se muestra en menús
        // y ayuda, pero el editor no lo intercepta y no se puede reasignar.
        bool bNativeChord = false;
        std::function<void()> Execute;
        // Opcionales: sin ellos, siempre habilitado y sin marca.
        std::function<bool()> CanExecute;
        std::function<bool()> IsChecked;
        // Opcional: sobre qué actuaría ahora ("Mover Faro_3"). El menú lo añade al nombre al abrirse:
        // "Deshacer: Mover Faro_3". Vacío = solo el nombre.
        std::function<FString()> Subject;
        // Opcional: qué decir si se pide cuando no está disponible, en vez del aviso general.
        FText DisabledText;
        // Opcional: lo mismo cuando el motivo depende de lo elegido. Vacío = DisabledText.
        std::function<FString()> DisabledReason;
    };

    struct FCommand : FCommandInfo
    {
        FKeyChord Chord; // atajo vigente (el predeterminado o el del archivo de configuración)
        FName PrimaryMenu; // primer menú que lo contiene: da la ruta que muestra la paleta
    };

    // Elemento de un menú definido en el registro.
    struct FMenuItem
    {
        enum class EKind : uint8
        {
            Command,
            Submenu,
            Separator,
        };
        EKind Kind = EKind::Separator;
        int32 Command = -1; // índice en el registro
        FName Submenu;
    };

    struct FMenuDefinition
    {
        FName Id;
        FText Label; // con & para la letra de acceso
        FName Parent; // primer menú que lo incluye (vacío en la raíz)
        TArray<FMenuItem> Items;
    };

    // Archivo de atajos (Saved/Config/EditorShortcuts.json). Se guarda la lista completa para
    // que quien quiera cambiar un atajo vea todos los nombres de comando sin buscarlos.
    struct FShortcutBinding
    {
        FARO_STRUCT(FShortcutBinding)
        FARO_PROPERTY("Atajos", FString, Command);
        FARO_PROPERTY("Atajos", FString, Chord);
    };

    struct FShortcutSettings
    {
        FARO_STRUCT(FShortcutSettings)
        // 2 (etapa 03C): F1 pasa a ser la ayuda contextual y la lista de atajos va a Ctrl+F1.
        // 3 (etapa 11D): Ctrl+Intro pasa de empezar un cable a añadir un nodo después.
        FARO_PROPERTY("Atajos", int32, Version) = 3;
        FARO_PROPERTY("Atajos", TArray<FShortcutBinding>, Bindings);
    };

    // Formato de la lista de atajos generada desde el registro.
    enum class EShortcutListFormat : uint8
    {
        PlainText, // ayuda del editor (Ayuda > Atajos): una línea por orden, fácil de leer con flechas
        Markdown,  // tabla de docs/ACCESIBILIDAD.md (Editor --exportar-atajos)
    };

    struct FShortcutConflict
    {
        int32 First = -1;  // índices en el registro (First < Second)
        int32 Second = -1;
        FKeyChord Chord;
    };

    // Resultado de aplicar un archivo de atajos: problemas ya redactados para leer en voz alta.
    struct FShortcutReport
    {
        TArray<FString> Problems;
        TArray<FShortcutConflict> Conflicts; // detectados (antes de resolverlos)
        int32 Applied = 0;
    };

    class FCommandRegistry
    {
    public:
        static constexpr std::string_view RootMenu = "Raiz";

        // Devuelve el índice del comando. Ids repetidos: check.
        int32 Register(FCommandInfo Info);
        [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Commands.size()); }
        [[nodiscard]] const FCommand& Get(int32 Index) const { return Commands[static_cast<size_t>(Index)]; }
        [[nodiscard]] int32 FindIndex(FName Id) const;

        // Menús. La raíz (barra de menús) es RootMenu y existe siempre.
        void AddMenu(FName Id, FText Label);
        void AddMenuCommand(FName Menu, FName Command);
        void AddMenuSeparator(FName Menu);
        void AddSubmenu(FName Parent, FName Child);
        [[nodiscard]] const FMenuDefinition* FindMenu(FName Id) const;
        // "Ver: Mover panel activo a: Izquierda" (sin letras de acceso). Lo que muestra la paleta.
        [[nodiscard]] FString GetDisplayPath(int32 Index) const;
        // Nombre del comando sin & ni "...": "Guardar".
        [[nodiscard]] FString GetPlainName(int32 Index) const;
        // Descripción y atajo: "Guarda el nivel actual. (Ctrl+S)". Información sobre
        // herramientas y texto de ayuda accesible de la barra de herramientas.
        [[nodiscard]] FString GetTooltip(int32 Index) const;
        // Menú de la barra al que pertenece ("Ver" para "Ver: Ir a panel: Viewport"); vacío si
        // el comando no está en ningún menú.
        [[nodiscard]] FString GetTopMenuName(int32 Index) const;
        // Todas las órdenes agrupadas por menú, en el orden de los menús, con su atajo vigente y
        // su descripción. Única fuente de la ayuda de atajos y de la tabla de la documentación.
        [[nodiscard]] FString DescribeShortcuts(EShortcutListFormat Format) const;

        // Comando que responde al atajo en el contexto activo (-1 si ninguno). Primero los del
        // contexto concreto, luego los globales. Los de atajo nativo no se devuelven nunca.
        [[nodiscard]] int32 FindByChord(const FKeyChord& Chord, FName ActiveContext, bool bInTextInput) const;

        [[nodiscard]] bool IsEnabled(int32 Index) const;
        [[nodiscard]] bool IsChecked(int32 Index) const;
        // Ejecuta si está habilitado. Devuelve false si no lo estaba.
        bool Execute(int32 Index) const;

        // Pares de comandos con el mismo atajo en contextos que se solapan.
        [[nodiscard]] TArray<FShortcutConflict> FindConflicts() const;
        // Órdenes que alguien no podría encontrar o entender: sin nombre, sin descripción, fuera de los menús (solo con
        // teclado) o con el atajo repetido. Una frase por problema (15B).
        [[nodiscard]] TArray<FString> FindAccessibilityProblems() const;
        // Aplica un archivo de atajos sobre los predeterminados. Ids desconocidos, atajos que no
        // se entienden, reservados o de comandos nativos se ignoran con un aviso. Si quedan
        // conflictos, el atajo se quita del comando cuyo atajo cambió el usuario.
        FShortcutReport ApplySettings(const FShortcutSettings& Settings);
        [[nodiscard]] FShortcutSettings MakeSettings() const;
        void ResetToDefaults();

        // Búsqueda difusa para la paleta: índices ordenados por relevancia. Consulta vacía:
        // todos, en el orden de los menús.
        [[nodiscard]] TArray<int32> Search(std::string_view Query) const;

    private:
        void CollectMenuOrder(FName Menu, TArray<int32>& Out, TArray<FName>& Visited) const;

        TArray<FCommand> Commands;
        TArray<FMenuDefinition> Menus;
    };

    // Puntuación de coincidencia difusa (mayor = mejor; -1 = no coincide). Sin distinguir
    // mayúsculas ni tildes; cada palabra de la consulta debe aparecer como subsecuencia. Se
    // premian coincidencias seguidas y al principio de palabra. Pública para las pruebas.
    [[nodiscard]] int32 FuzzyMatchScore(std::string_view Query, std::string_view Candidate);
}
