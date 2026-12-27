// EditorCommands.cpp — registro de Comandos, atajos y búsqueda difusa (ver EditorCommands.h).
#include "EditorCommands.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cwctype>
#include <string>

#include "Assert.h"
#include "EditorContext.h"

namespace Faro::Editor
{
    namespace
    {
        // Nombre de configuración (invariante) y nombre para personas (traducible) de cada
        // tecla especial. Letras, cifras y F1-F24 se componen aparte.
        struct FKeyName
        {
            uint16 Key;
            const char* ConfigName;
            const char* Alias; // nombre alternativo aceptado al leer (puede ser nullptr)
            const char* TextKey;
            const char* TextSource;
        };

        constexpr FKeyName SpecialKeys[] = {
            {VK_ESCAPE, "Escape", "Esc", "TeclaEsc", "Esc"},
            {VK_TAB, "Tab", nullptr, "TeclaTab", "Tab"},
            {VK_RETURN, "Enter", "Intro", "TeclaIntro", "Intro"},
            {VK_SPACE, "Space", "Espacio", "TeclaEspacio", "Espacio"},
            {VK_BACK, "Backspace", "Retroceso", "TeclaRetroceso", "Retroceso"},
            {VK_INSERT, "Insert", nullptr, "TeclaInsert", "Insert"},
            {VK_DELETE, "Delete", "Supr", "TeclaSupr", "Supr"},
            {VK_HOME, "Home", "Inicio", "TeclaInicio", "Inicio"},
            {VK_END, "End", "Fin", "TeclaFin", "Fin"},
            {VK_PRIOR, "PageUp", "RePag", "TeclaRePag", "Re Pág"},
            {VK_NEXT, "PageDown", "AvPag", "TeclaAvPag", "Av Pág"},
            {VK_LEFT, "Left", nullptr, "TeclaIzquierda", "Flecha izquierda"},
            {VK_RIGHT, "Right", nullptr, "TeclaDerecha", "Flecha derecha"},
            {VK_UP, "Up", nullptr, "TeclaArriba", "Flecha arriba"},
            {VK_DOWN, "Down", nullptr, "TeclaAbajo", "Flecha abajo"},
            {VK_APPS, "Apps", "Aplicacion", "TeclaAplicacion", "Aplicación"},
            {VK_OEM_COMMA, "Comma", "Coma", "TeclaComa", "Coma"},
            // Teclas + y - de la fila principal (04C: grosor de líneas del viewport).
            {VK_OEM_PLUS, "Plus", "Mas", "TeclaMas", "Más"},
            {VK_OEM_MINUS, "Minus", "Menos", "TeclaMenos", "Menos"},
        };

        bool EqualsIgnoreCase(std::string_view A, std::string_view B)
        {
            return A.size() == B.size() &&
                   std::equal(A.begin(), A.end(), B.begin(),
                              [](char X, char Y) { return std::tolower(static_cast<unsigned char>(X)) == std::tolower(static_cast<unsigned char>(Y)); });
        }

        std::string_view Trim(std::string_view Text)
        {
            while (!Text.empty() && (Text.front() == ' ' || Text.front() == '\t'))
            {
                Text.remove_prefix(1);
            }
            while (!Text.empty() && (Text.back() == ' ' || Text.back() == '\t'))
            {
                Text.remove_suffix(1);
            }
            return Text;
        }

        // Clave sin letras de acceso: "&Guardar" → "Guardar", "&&" → "&". También quita "..."
        // final: en la paleta no hace falta avisar de que se abrirá un diálogo.
        FString StripMnemonic(const FString& Label)
        {
            std::string Result;
            const std::string_view Text = Label.View();
            for (size_t Index = 0; Index < Text.size(); ++Index)
            {
                if (Text[Index] == '&')
                {
                    if (Index + 1 < Text.size() && Text[Index + 1] == '&')
                    {
                        Result.push_back('&');
                        ++Index;
                    }
                    continue;
                }
                Result.push_back(Text[Index]);
            }
            if (Result.ends_with("..."))
            {
                Result.resize(Result.size() - 3);
            }
            return FString(std::move(Result));
        }

        // Minúsculas y sin tildes (á→a, ü→u, ñ→n): quien busca "menu" encuentra "Menú".
        std::wstring NormalizeForSearch(std::string_view Utf8)
        {
            std::wstring Text = FString(Utf8).ToWide();
            for (wchar_t& Char : Text)
            {
                Char = static_cast<wchar_t>(std::towlower(Char));
                switch (Char)
                {
                case L'á': case L'à': case L'ä': case L'â': Char = L'a'; break;
                case L'é': case L'è': case L'ë': case L'ê': Char = L'e'; break;
                case L'í': case L'ì': case L'ï': case L'î': Char = L'i'; break;
                case L'ó': case L'ò': case L'ö': case L'ô': Char = L'o'; break;
                case L'ú': case L'ù': case L'ü': case L'û': Char = L'u'; break;
                case L'ñ': Char = L'n'; break;
                case L'ç': Char = L'c'; break;
                default: break;
                }
            }
            return Text;
        }

        bool IsWordStart(const std::wstring& Text, size_t Index)
        {
            return Index == 0 || !std::iswalnum(Text[Index - 1]);
        }

        // Mejor puntuación de una palabra de la consulta como subsecuencia del candidato.
        int32 ScoreToken(const std::wstring& Token, const std::wstring& Candidate)
        {
            int32 Best = -1;
            // Se prueba cada posible inicio y se avanza con avidez: suficiente para frases
            // cortas como los nombres de comandos.
            for (size_t Start = 0; Start < Candidate.size(); ++Start)
            {
                if (Candidate[Start] != Token[0])
                {
                    continue;
                }
                int32 Score = 0;
                size_t Position = Start;
                size_t Previous = std::wstring::npos;
                bool bMatched = true;
                for (const wchar_t Char : Token)
                {
                    while (Position < Candidate.size() && Candidate[Position] != Char)
                    {
                        ++Position;
                    }
                    if (Position >= Candidate.size())
                    {
                        bMatched = false;
                        break;
                    }
                    Score += 1;
                    if (Previous != std::wstring::npos && Position == Previous + 1)
                    {
                        Score += 5; // letras seguidas
                    }
                    else if (Previous != std::wstring::npos)
                    {
                        Score -= std::min<int32>(static_cast<int32>(Position - Previous - 1), 3); // hueco
                    }
                    if (IsWordStart(Candidate, Position))
                    {
                        Score += 8; // principio de palabra ("gp" → "Guardar Proyecto")
                    }
                    Previous = Position;
                    ++Position;
                }
                if (bMatched)
                {
                    if (Candidate.compare(Start, Token.size(), Token) == 0)
                    {
                        Score += 10; // la palabra aparece entera
                    }
                    Best = std::max(Best, Score);
                }
            }
            return Best;
        }

        bool ContextsOverlap(FName A, FName B)
        {
            static const FName Global("Global");
            return A == B || A == Global || B == Global;
        }
    }

    // -------------------------------------------------------------------------------------
    // FKeyChord
    // -------------------------------------------------------------------------------------

    FString FKeyChord::ToDisplayString() const
    {
        if (!IsValid())
        {
            return FString();
        }
        std::string Result;
        if (Has(Control))
        {
            Result += FARO_TEXT("Editor", "TeclaCtrl", "Ctrl").ToString().View();
            Result += '+';
        }
        if (Has(Alt))
        {
            Result += FARO_TEXT("Editor", "TeclaAlt", "Alt").ToString().View();
            Result += '+';
        }
        if (Has(Shift))
        {
            Result += FARO_TEXT("Editor", "TeclaMayus", "Mayús").ToString().View();
            Result += '+';
        }
        for (const FKeyName& Name : SpecialKeys)
        {
            if (Name.Key == Key)
            {
                Result += FText::FromKey("Editor", Name.TextKey, Name.TextSource).ToString().View();
                return FString(std::move(Result));
            }
        }
        // Letras, cifras y teclas de función se escriben igual en todos los idiomas: se toma la
        // última parte del nombre de configuración ("Ctrl+Shift+P" → "P").
        const FString Config = ToConfigString();
        const std::string_view ConfigView = Config.View();
        const size_t Plus = ConfigView.rfind('+');
        Result += Plus == std::string_view::npos ? ConfigView : ConfigView.substr(Plus + 1);
        return FString(std::move(Result));
    }

    FString FKeyChord::ToConfigString() const
    {
        if (!IsValid())
        {
            return FString();
        }
        std::string Result;
        if (Has(Control))
        {
            Result += "Ctrl+";
        }
        if (Has(Alt))
        {
            Result += "Alt+";
        }
        if (Has(Shift))
        {
            Result += "Shift+";
        }
        if ((Key >= 'A' && Key <= 'Z') || (Key >= '0' && Key <= '9'))
        {
            Result += static_cast<char>(Key);
        }
        else if (Key >= VK_F1 && Key <= VK_F24)
        {
            Result += "F" + std::to_string(Key - VK_F1 + 1);
        }
        else
        {
            bool bFound = false;
            for (const FKeyName& Name : SpecialKeys)
            {
                if (Name.Key == Key)
                {
                    Result += Name.ConfigName;
                    bFound = true;
                    break;
                }
            }
            if (!bFound)
            {
                Result += "VK" + std::to_string(Key); // tecla sin nombre: se conserva el código
            }
        }
        return FString(std::move(Result));
    }

    bool FKeyChord::Parse(std::string_view Text, FKeyChord& Out)
    {
        Out = FKeyChord();
        Text = Trim(Text);
        if (Text.empty() || EqualsIgnoreCase(Text, "None"))
        {
            return true;
        }
        FKeyChord Result;
        while (!Text.empty())
        {
            // "Ctrl++" no existe: '+' siempre separa.
            const size_t Plus = Text.find('+');
            const std::string_view Part = Trim(Text.substr(0, Plus));
            Text = Plus == std::string_view::npos ? std::string_view() : Text.substr(Plus + 1);
            const bool bLast = Plus == std::string_view::npos;
            if (Part.empty())
            {
                return false;
            }
            if (!bLast)
            {
                if (EqualsIgnoreCase(Part, "Ctrl") || EqualsIgnoreCase(Part, "Control"))
                {
                    Result.Modifiers |= Control;
                }
                else if (EqualsIgnoreCase(Part, "Shift") || EqualsIgnoreCase(Part, "Mayús") || EqualsIgnoreCase(Part, "Mayus"))
                {
                    Result.Modifiers |= Shift;
                }
                else if (EqualsIgnoreCase(Part, "Alt"))
                {
                    Result.Modifiers |= Alt;
                }
                else
                {
                    return false;
                }
                continue;
            }
            if (Part.size() == 1 && std::isalnum(static_cast<unsigned char>(Part[0])))
            {
                Result.Key = static_cast<uint16>(std::toupper(static_cast<unsigned char>(Part[0])));
            }
            else if (Part.size() >= 2 && (Part[0] == 'F' || Part[0] == 'f') &&
                     std::all_of(Part.begin() + 1, Part.end(), [](char C) { return std::isdigit(static_cast<unsigned char>(C)) != 0; }))
            {
                const int Number = std::stoi(std::string(Part.substr(1)));
                if (Number < 1 || Number > 24)
                {
                    return false;
                }
                Result.Key = static_cast<uint16>(VK_F1 + Number - 1);
            }
            else if (Part.size() > 2 && EqualsIgnoreCase(Part.substr(0, 2), "VK") &&
                     std::all_of(Part.begin() + 2, Part.end(), [](char C) { return std::isdigit(static_cast<unsigned char>(C)) != 0; }))
            {
                const int Code = std::stoi(std::string(Part.substr(2)));
                if (Code <= 0 || Code > 0xFE)
                {
                    return false;
                }
                Result.Key = static_cast<uint16>(Code);
            }
            else
            {
                for (const FKeyName& Name : SpecialKeys)
                {
                    if (EqualsIgnoreCase(Part, Name.ConfigName) || (Name.Alias != nullptr && EqualsIgnoreCase(Part, Name.Alias)))
                    {
                        Result.Key = Name.Key;
                    }
                }
                if (Result.Key == 0)
                {
                    return false;
                }
            }
        }
        if (Result.Key == 0)
        {
            return false;
        }
        Out = Result;
        return true;
    }

    bool IsReservedChord(const FKeyChord& Chord)
    {
        if (!Chord.IsValid())
        {
            return false;
        }
        const uint16 Key = Chord.Key;
        const bool bCtrlOrAlt = Chord.Has(FKeyChord::Control) || Chord.Has(FKeyChord::Alt);
        // Navegación y edición básicas: Tab, Intro, Espacio, flechas, Inicio/Fin, Re/Av Pág,
        // Retroceso, Supr y cualquier letra o cifra sin Ctrl ni Alt (escribir).
        const bool bNavigationKey = Key == VK_TAB || Key == VK_RETURN || Key == VK_SPACE || Key == VK_BACK ||
                                    Key == VK_DELETE || Key == VK_HOME || Key == VK_END || Key == VK_PRIOR ||
                                    Key == VK_NEXT || Key == VK_LEFT || Key == VK_RIGHT || Key == VK_UP || Key == VK_DOWN ||
                                    (Key >= 'A' && Key <= 'Z') || (Key >= '0' && Key <= '9');
        if (bNavigationKey && !bCtrlOrAlt)
        {
            return true;
        }
        // Menús de Windows y del control: F10, Mayús+F10, tecla Aplicación; cerrar: Alt+F4.
        if (Key == VK_F10 && (Chord.Modifiers == 0 || Chord.Modifiers == FKeyChord::Shift))
        {
            return true;
        }
        if (Key == VK_APPS)
        {
            return true;
        }
        if (Key == VK_F4 && Chord.Modifiers == FKeyChord::Alt)
        {
            return true;
        }
        // Alt+letra o Alt+cifra solos son las letras de acceso de la barra de menús (Alt+V abre
        // Ver): si una orden se los quedara, quien usa teclado perdería el menú.
        if (Chord.Modifiers == FKeyChord::Alt && ((Key >= 'A' && Key <= 'Z') || (Key >= '0' && Key <= '9')))
        {
            return true;
        }
        // Alt+Tab, Alt+Esc y Ctrl+Esc son del sistema.
        if ((Key == VK_TAB || Key == VK_ESCAPE) && Chord.Has(FKeyChord::Alt))
        {
            return true;
        }
        if (Key == VK_ESCAPE && Chord.Modifiers == FKeyChord::Control)
        {
            return true;
        }
        return false;
    }

    // -------------------------------------------------------------------------------------
    // FCommandRegistry
    // -------------------------------------------------------------------------------------

    int32 FCommandRegistry::Register(FCommandInfo Info)
    {
        checkf(FindIndex(Info.Id) == INDEX_NONE, "Comando registrado dos veces: {}", Info.Id.ToString());
        FCommand Command;
        static_cast<FCommandInfo&>(Command) = std::move(Info);
        Command.Chord = Command.DefaultChord;
        Commands.push_back(std::move(Command));
        return Num() - 1;
    }

    int32 FCommandRegistry::FindIndex(FName Id) const
    {
        for (int32 Index = 0; Index < Num(); ++Index)
        {
            if (Commands[static_cast<size_t>(Index)].Id == Id)
            {
                return Index;
            }
        }
        return INDEX_NONE;
    }

    void FCommandRegistry::AddMenu(FName Id, FText Label)
    {
        checkf(FindMenu(Id) == nullptr, "Menú definido dos veces: {}", Id.ToString());
        FMenuDefinition Menu;
        Menu.Id = Id;
        Menu.Label = std::move(Label);
        Menus.push_back(std::move(Menu));
    }

    const FMenuDefinition* FCommandRegistry::FindMenu(FName Id) const
    {
        for (const FMenuDefinition& Menu : Menus)
        {
            if (Menu.Id == Id)
            {
                return &Menu;
            }
        }
        return nullptr;
    }

    void FCommandRegistry::AddMenuCommand(FName Menu, FName Command)
    {
        if (FindMenu(Menu) == nullptr && Menu == FName(RootMenu))
        {
            AddMenu(Menu, FText());
        }
        auto* Definition = const_cast<FMenuDefinition*>(FindMenu(Menu));
        const int32 Index = FindIndex(Command);
        checkf(Definition != nullptr && Index != INDEX_NONE, "Menú {} u orden {} desconocidos", Menu.ToString(), Command.ToString());
        FMenuItem Item;
        Item.Kind = FMenuItem::EKind::Command;
        Item.Command = Index;
        Definition->Items.push_back(Item);
        FCommand& Target = Commands[static_cast<size_t>(Index)];
        if (Target.PrimaryMenu.IsNone())
        {
            Target.PrimaryMenu = Menu;
        }
    }

    void FCommandRegistry::AddMenuSeparator(FName Menu)
    {
        auto* Definition = const_cast<FMenuDefinition*>(FindMenu(Menu));
        check(Definition != nullptr);
        Definition->Items.push_back(FMenuItem{});
    }

    void FCommandRegistry::AddSubmenu(FName Parent, FName Child)
    {
        if (FindMenu(Parent) == nullptr && Parent == FName(RootMenu))
        {
            AddMenu(Parent, FText());
        }
        auto* ParentMenu = const_cast<FMenuDefinition*>(FindMenu(Parent));
        auto* ChildMenu = const_cast<FMenuDefinition*>(FindMenu(Child));
        checkf(ParentMenu != nullptr && ChildMenu != nullptr, "Menús {} o {} desconocidos", Parent.ToString(), Child.ToString());
        FMenuItem Item;
        Item.Kind = FMenuItem::EKind::Submenu;
        Item.Submenu = Child;
        ParentMenu->Items.push_back(Item);
        if (ChildMenu->Parent.IsNone())
        {
            ChildMenu->Parent = Parent;
        }
    }

    FString FCommandRegistry::GetPlainName(int32 Index) const
    {
        return StripMnemonic(Get(Index).Label.ToString());
    }

    FString FCommandRegistry::GetTooltip(int32 Index) const
    {
        const FCommand& Command = Get(Index);
        std::string Text(Command.Description.IsEmpty() ? GetPlainName(Index).View() : Command.Description.ToString().View());
        if (Command.Chord.IsValid())
        {
            Text += " (";
            Text += Command.Chord.ToDisplayString().View();
            Text += ")";
        }
        return FString(std::move(Text));
    }

    FString FCommandRegistry::GetDisplayPath(int32 Index) const
    {
        // Se sube por los menús padre hasta la raíz: "Ver: Mover panel activo a: Izquierda".
        std::string Path(GetPlainName(Index).View());
        FName Menu = Get(Index).PrimaryMenu;
        const FName Root(RootMenu);
        for (int32 Depth = 0; Depth < 8 && !Menu.IsNone() && Menu != Root; ++Depth)
        {
            const FMenuDefinition* Definition = FindMenu(Menu);
            if (Definition == nullptr)
            {
                break;
            }
            Path = std::string(StripMnemonic(Definition->Label.ToString()).View()) + ": " + Path;
            Menu = Definition->Parent;
        }
        return FString(std::move(Path));
    }

    FString FCommandRegistry::GetTopMenuName(int32 Index) const
    {
        FName Menu = Get(Index).PrimaryMenu;
        const FName Root(RootMenu);
        const FMenuDefinition* Top = nullptr;
        for (int32 Depth = 0; Depth < 8 && !Menu.IsNone() && Menu != Root; ++Depth)
        {
            Top = FindMenu(Menu);
            if (Top == nullptr)
            {
                break;
            }
            Menu = Top->Parent;
        }
        return Top != nullptr ? StripMnemonic(Top->Label.ToString()) : FString();
    }

    FString FCommandRegistry::DescribeShortcuts(EShortcutListFormat Format) const
    {
        const bool bMarkdown = Format == EShortcutListFormat::Markdown;
        // En Markdown, una barra vertical dentro de una celda rompería la tabla.
        auto Cell = [bMarkdown](const FString& Text)
        {
            std::string Out(Text.View());
            if (bMarkdown)
            {
                for (size_t Position = Out.find('|'); Position != std::string::npos; Position = Out.find('|', Position + 2))
                {
                    Out.replace(Position, 1, "\\|");
                }
            }
            return Out;
        };
        const FString NoChord = FARO_TEXT("Editor", "SinAtajo", "sin atajo").ToString();
        const FString NativeNote = FARO_TEXT("Editor", "AtajoDeWindows", "(lo resuelve Windows)").ToString();
        const FString OtherGroup = FARO_TEXT("Editor", "GrupoOtras", "Otras órdenes").ToString();

        std::string Out;
        std::string CurrentGroup;
        bool bFirstGroup = true;
        for (const int32 Index : Search(""))
        {
            const FCommand& Command = Get(Index);
            FString Group = GetTopMenuName(Index);
            if (Group.IsEmpty())
            {
                Group = OtherGroup;
            }
            if (bFirstGroup || CurrentGroup != Group.View())
            {
                // Cabecera de grupo: en texto plano, una línea sola (el lector la lee como título).
                CurrentGroup = std::string(Group.View());
                if (!bFirstGroup)
                {
                    Out += "\n";
                }
                if (bMarkdown)
                {
                    Out += "#### " + Cell(Group) + "\n\n| Orden | Atajo | Descripción |\n|---|---|---|\n";
                }
                else
                {
                    Out += CurrentGroup + "\n";
                }
                bFirstGroup = false;
            }

            // Ruta sin el menú principal: "Ir a panel: Viewport".
            std::string Name(GetDisplayPath(Index).View());
            if (Name.starts_with(CurrentGroup + ": "))
            {
                Name.erase(0, CurrentGroup.size() + 2);
            }
            std::string ChordText(Command.Chord.IsValid() ? Command.Chord.ToDisplayString().View() : NoChord.View());
            if (Command.bNativeChord)
            {
                ChordText += " ";
                ChordText += NativeNote.View();
            }
            const std::string Description = Cell(Command.Description.ToString());
            if (bMarkdown)
            {
                Out += "| " + Cell(FString(Name)) + " | " + Cell(FString(ChordText)) + " | " + Description + " |\n";
            }
            else
            {
                // "Guardar: Ctrl+S. Guarda el nivel actual." Atajo antes de la descripción: es lo
                // que se busca al recorrer la lista con las flechas.
                Out += "  " + Name + ": " + ChordText + ". " + Description + "\n";
            }
        }
        return FString(std::move(Out));
    }

    int32 FCommandRegistry::FindByChord(const FKeyChord& Chord, FName ActiveContext, bool bInTextInput) const
    {
        if (!Chord.IsValid())
        {
            return INDEX_NONE;
        }
        const FName Global("Global");
        int32 GlobalMatch = INDEX_NONE;
        for (int32 Index = 0; Index < Num(); ++Index)
        {
            const FCommand& Command = Get(Index);
            if (Command.Chord != Chord || Command.bNativeChord || (bInTextInput && Command.bTextInputPassThrough))
            {
                continue;
            }
            if (Command.Context == ActiveContext && Command.Context != Global)
            {
                return Index; // el contexto concreto gana al global
            }
            if (Command.Context == Global && GlobalMatch == INDEX_NONE)
            {
                GlobalMatch = Index;
            }
        }
        return GlobalMatch;
    }

    bool FCommandRegistry::IsEnabled(int32 Index) const
    {
        const FCommand& Command = Get(Index);
        return !Command.CanExecute || Command.CanExecute();
    }

    bool FCommandRegistry::IsChecked(int32 Index) const
    {
        const FCommand& Command = Get(Index);
        return Command.IsChecked && Command.IsChecked();
    }

    bool FCommandRegistry::Execute(int32 Index) const
    {
        if (Index < 0 || Index >= Num() || !IsEnabled(Index))
        {
            return false;
        }
        if (const FCommand& Command = Get(Index); Command.Execute)
        {
            Command.Execute();
        }
        return true;
    }

    TArray<FShortcutConflict> FCommandRegistry::FindConflicts() const
    {
        TArray<FShortcutConflict> Result;
        for (int32 First = 0; First < Num(); ++First)
        {
            for (int32 Second = First + 1; Second < Num(); ++Second)
            {
                const FCommand& A = Get(First);
                const FCommand& B = Get(Second);
                if (A.Chord.IsValid() && A.Chord == B.Chord && ContextsOverlap(A.Context, B.Context))
                {
                    Result.push_back({First, Second, A.Chord});
                }
            }
        }
        return Result;
    }

    void FCommandRegistry::ResetToDefaults()
    {
        for (FCommand& Command : Commands)
        {
            Command.Chord = Command.DefaultChord;
        }
    }

    TArray<FString> FCommandRegistry::FindAccessibilityProblems() const
    {
        TArray<FString> Problems;
        TArray<int32> Reachable;
        TArray<FName> Visited;
        CollectMenuOrder(FName(RootMenu), Reachable, Visited);
        for (int32 Index = 0; Index < Num(); ++Index)
        {
            const FCommand& Command = Get(Index);
            if (GetPlainName(Index).IsEmpty())
            {
                Problems.push_back(FString::Printf("{}: no tiene nombre.", Command.Id));
            }
            if (Command.Description.ToString().IsEmpty())
            {
                Problems.push_back(FString::Printf("{}: no tiene descripción.", Command.Id));
            }
            if (std::find(Reachable.begin(), Reachable.end(), Index) == Reachable.end())
            {
                Problems.push_back(FString::Printf("{}: no está en la barra de menús, así que no se llega con el ratón.", Command.Id));
            }
        }
        for (const FShortcutConflict& Conflict : FindConflicts())
        {
            if (Get(Conflict.First).Context != Get(Conflict.Second).Context)
            {
                continue; // a propósito: en su panel, el atajo del panel manda sobre el global (FindByChord)
            }
            Problems.push_back(FString::Printf("{} y {}: comparten el atajo {}.", Get(Conflict.First).Id, Get(Conflict.Second).Id, Conflict.Chord.ToDisplayString()));
        }
        return Problems;
    }

    FShortcutReport FCommandRegistry::ApplySettings(const FShortcutSettings& Settings)
    {
        FShortcutReport Report;
        ResetToDefaults();
        for (const FShortcutBinding& Binding : Settings.Bindings)
        {
            const FName Id = FName::Find(Binding.Command.View());
            const int32 Index = Id.IsNone() ? INDEX_NONE : FindIndex(Id);
            if (Index == INDEX_NONE)
            {
                Report.Problems.push_back(FormatText(FARO_TEXT("Editor", "AtajoOrdenDesconocida",
                                                                   "El archivo de atajos nombra una orden que no existe: «{}»."),
                                                         Binding.Command));
                continue;
            }
            FCommand& Command = Commands[static_cast<size_t>(Index)];
            FKeyChord Chord;
            if (!FKeyChord::Parse(Binding.Chord.View(), Chord))
            {
                Report.Problems.push_back(FormatText(
                    FARO_TEXT("Editor", "AtajoIlegible", "No se entiende el atajo «{}» de «{}»; se mantiene {}."), Binding.Chord,
                    GetPlainName(Index), Command.Chord.IsValid() ? Command.Chord.ToDisplayString() : FString("-")));
                continue;
            }
            if (Chord == Command.Chord)
            {
                continue; // sin cambios
            }
            if (Command.bNativeChord)
            {
                Report.Problems.push_back(FormatText(
                    FARO_TEXT("Editor", "AtajoNativo", "El atajo de «{}» lo gestiona Windows y no se puede cambiar."),
                    GetPlainName(Index)));
                continue;
            }
            if (IsReservedChord(Chord))
            {
                Report.Problems.push_back(FormatText(
                    FARO_TEXT("Editor", "AtajoReservado",
                              "{} está reservado para navegar o escribir y no se puede asignar a «{}»."),
                    Chord.ToDisplayString(), GetPlainName(Index)));
                continue;
            }
            Command.Chord = Chord;
            ++Report.Applied;
        }

        // Conflictos: se informan todos y se quita el atajo del comando que cambió el usuario
        // (si los dos cambiaron, del segundo). Si ninguno cambió es un error del propio editor:
        // se informa igual para que se vea.
        Report.Conflicts = FindConflicts();
        for (const FShortcutConflict& Conflict : Report.Conflicts)
        {
            FCommand& First = Commands[static_cast<size_t>(Conflict.First)];
            FCommand& Second = Commands[static_cast<size_t>(Conflict.Second)];
            if (First.Chord != Conflict.Chord || Second.Chord != Conflict.Chord)
            {
                continue; // ya resuelto por un conflicto anterior
            }
            int32 Loser = INDEX_NONE;
            if (Second.Chord != Second.DefaultChord)
            {
                Loser = Conflict.Second;
            }
            else if (First.Chord != First.DefaultChord)
            {
                Loser = Conflict.First;
            }
            if (Loser == INDEX_NONE)
            {
                Report.Problems.push_back(FormatText(
                    FARO_TEXT("Editor", "AtajoConflictoInterno", "Conflicto de atajos: {} lo usan «{}» y «{}»."),
                    Conflict.Chord.ToDisplayString(), GetDisplayPath(Conflict.First), GetDisplayPath(Conflict.Second)));
                continue;
            }
            const int32 Winner = Loser == Conflict.First ? Conflict.Second : Conflict.First;
            Commands[static_cast<size_t>(Loser)].Chord = FKeyChord();
            Report.Problems.push_back(FormatText(
                FARO_TEXT("Editor", "AtajoConflicto",
                          "Conflicto de atajos: {} ya es de «{}». Se ha dejado «{}» sin atajo; cámbialo en el archivo de atajos."),
                Conflict.Chord.ToDisplayString(), GetDisplayPath(Winner), GetDisplayPath(Loser)));
        }
        return Report;
    }

    FShortcutSettings FCommandRegistry::MakeSettings() const
    {
        FShortcutSettings Settings;
        for (const FCommand& Command : Commands)
        {
            if (Command.bNativeChord)
            {
                continue;
            }
            FShortcutBinding Binding;
            Binding.Command = Command.Id.ToString();
            Binding.Chord = Command.Chord.IsValid() ? Command.Chord.ToConfigString() : FString("None");
            Settings.Bindings.push_back(Binding);
        }
        return Settings;
    }

    void FCommandRegistry::CollectMenuOrder(FName Menu, TArray<int32>& Out, TArray<FName>& Visited) const
    {
        if (std::find(Visited.begin(), Visited.end(), Menu) != Visited.end())
        {
            return;
        }
        Visited.push_back(Menu);
        const FMenuDefinition* Definition = FindMenu(Menu);
        if (Definition == nullptr)
        {
            return;
        }
        for (const FMenuItem& Item : Definition->Items)
        {
            if (Item.Kind == FMenuItem::EKind::Command &&
                std::find(Out.begin(), Out.end(), Item.Command) == Out.end())
            {
                Out.push_back(Item.Command);
            }
            else if (Item.Kind == FMenuItem::EKind::Submenu)
            {
                CollectMenuOrder(Item.Submenu, Out, Visited);
            }
        }
    }

    TArray<int32> FCommandRegistry::Search(std::string_view Query) const
    {
        // Orden base: el de la barra de menús; después, lo que no esté en ningún menú.
        TArray<int32> Ordered;
        TArray<FName> Visited;
        CollectMenuOrder(FName(RootMenu), Ordered, Visited);
        for (const FMenuDefinition& Menu : Menus)
        {
            CollectMenuOrder(Menu.Id, Ordered, Visited);
        }
        for (int32 Index = 0; Index < Num(); ++Index)
        {
            if (std::find(Ordered.begin(), Ordered.end(), Index) == Ordered.end())
            {
                Ordered.push_back(Index);
            }
        }
        if (Trim(Query).empty())
        {
            return Ordered;
        }

        struct FScored
        {
            int32 Index;
            int32 Score;
        };
        std::vector<FScored> Scored;
        for (const int32 Index : Ordered)
        {
            // Se busca en la ruta completa ("Ver: Ir a panel: Detalles") y en el atajo, para
            // que "ctrl+s" o "f6" también encuentren la orden. El nombre propio puntúa doble.
            const FString Plain = GetPlainName(Index);
            const FString Path = GetDisplayPath(Index);
            const FString Chord = Get(Index).Chord.ToDisplayString();
            const int32 NameScore = FuzzyMatchScore(Query, Plain.View());
            const int32 PathScore = FuzzyMatchScore(Query, Path.View());
            const int32 ChordScore = Chord.IsEmpty() ? -1 : FuzzyMatchScore(Query, Chord.View());
            const int32 Score = std::max({NameScore >= 0 ? NameScore * 2 : -1, PathScore, ChordScore});
            if (Score >= 0)
            {
                Scored.push_back({Index, Score});
            }
        }
        // Estable: a igual puntuación se respeta el orden de los menús.
        std::stable_sort(Scored.begin(), Scored.end(), [](const FScored& A, const FScored& B) { return A.Score > B.Score; });
        TArray<int32> Result;
        for (const FScored& Entry : Scored)
        {
            Result.push_back(Entry.Index);
        }
        return Result;
    }

    int32 FuzzyMatchScore(std::string_view Query, std::string_view Candidate)
    {
        const std::wstring NormalizedQuery = NormalizeForSearch(Query);
        const std::wstring NormalizedCandidate = NormalizeForSearch(Candidate);
        int32 Total = 0;
        bool bAnyToken = false;
        size_t Start = 0;
        while (Start < NormalizedQuery.size())
        {
            size_t End = NormalizedQuery.find(L' ', Start);
            End = End == std::wstring::npos ? NormalizedQuery.size() : End;
            if (End > Start)
            {
                const int32 Score = ScoreToken(NormalizedQuery.substr(Start, End - Start), NormalizedCandidate);
                if (Score < 0)
                {
                    return -1;
                }
                Total += Score;
                bAnyToken = true;
            }
            Start = End + 1;
        }
        return bAnyToken ? Total : 0;
    }
}
