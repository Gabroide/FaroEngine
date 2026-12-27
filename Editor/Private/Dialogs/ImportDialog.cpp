// ImportDialog.cpp — ver ImportDialog.h. Desde la 15B, un FFormDialog: se desplaza si no cabe y el error tiene su línea.
#include "Dialogs/ImportDialog.h"

#include <filesystem>
#include <format>
#include <optional>
#include <string>

#include "Dialogs/FormDialog.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int FolderId = 201;
        constexpr int ScaleId = 202;
        constexpr int FirstCheckId = 203;

        struct FCheck
        {
            HWND Control = nullptr;
            bool FAssetImportSettings::*Flag = nullptr;
        };

        HWND GetComboEdit(HWND Combo)
        {
            COMBOBOXINFO Info = {};
            Info.cbSize = sizeof(Info);
            return GetComboBoxInfo(Combo, &Info) ? Info.hwndItem : nullptr;
        }

        // Carpetas que ya existen en /Game, para elegirlas sin escribir.
        TArray<FString> FindFolders()
        {
            TArray<FString> Folders;
            Folders.push_back("/Game");
            const FVirtualFileSystem& Files = FVirtualFileSystem::Get();
            if (const std::optional<std::filesystem::path> Root = Files.Resolve("/Game"))
            {
                std::error_code Error;
                std::filesystem::recursive_directory_iterator It(*Root, std::filesystem::directory_options::skip_permission_denied, Error);
                for (const std::filesystem::recursive_directory_iterator End; !Error && It != End; It.increment(Error))
                {
                    std::error_code EntryError;
                    if (It->is_directory(EntryError))
                    {
                        Folders.push_back(FString::Printf("/Game/{}", FString::FromWide(It->path().lexically_relative(*Root).generic_wstring())));
                    }
                }
            }
            std::sort(Folders.begin(), Folders.end(), [](const FString& A, const FString& B) { return A.View() < B.View(); });
            return Folders;
        }

        [[nodiscard]] bool IsValidFolder(const FString& Folder)
        {
            const FString Lower = Folder.ToLower();
            return (Lower.View() == "/game" || Lower.StartsWith("/game/")) && Folder.View().find_first_of("<>:\"|?*") == std::string_view::npos &&
                   FVirtualFileSystem::Get().Resolve(Folder.View()).has_value();
        }

        // La escala se escribe entera (2,54 y 0,01): FormatEditorNumber redondea a un decimal.
        FString FormatScale(float Scale)
        {
            std::string Text = std::format("{:.6f}", Scale);
            // De float a texto con 6 decimales aparecen cifras de relleno (2.540000): se quitan.
            Text.erase(Text.find_last_not_of('0') + 1);
            if (Text.ends_with('.'))
            {
                Text.pop_back();
            }
            return FString(Text).Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View());
        }

        class FImportDialog final : public FFormDialog
        {
        public:
            bool Open(HWND Owner, FImportDialogValues& InOutValues, HFONT InFont)
            {
                Values = InOutValues;
                const FString Title = FString::Printf("{}: {}", FARO_TEXT("Editor", "ImportarTitulo", "Importar assets").ToString(), Values.Subject);
                // La ayuda de cada opción va en F1 y no como descripción UIA: NVDA la leería entera en cada Tab.
                if (!Run(Owner, InFont, Title,
                         FARO_TEXT("Editor", "ImportarAyudaGeneral",
                                   "Tab y Mayús+Tab recorren las opciones; Alt más la letra subrayada salta a una. Importar crea los assets; "
                                   "Cancelar cierra sin importar nada.")
                             .ToString()))
                {
                    return false;
                }
                InOutValues = Values;
                return true;
            }

        private:
            void CreateControls() override
            {
                SetDescription(FormatText(
                    FARO_TEXT("Editor", "ImportarIntro", "Opciones para {}. Intro importa, Esc cancela y F1 explica la opción con el foco."), Values.Subject));
                Folder = AddCombo(FolderId, FARO_TEXT("Editor", "ImportarCarpeta", "&Carpeta de destino:"), FindFolders(), Values.Folder, true);
                Describe(Folder, FARO_TEXT("Editor", "ImportarCarpetaNombre", "Carpeta de destino"),
                         FARO_TEXT("Editor", "ImportarCarpetaAyuda",
                                   "Elige una carpeta de la lista o escribe una nueva que empiece por /Game; si no existe, se crea."));
                if (Values.bHasMeshes)
                {
                    TArray<FString> Scales;
                    for (const float Value : {0.1f, 1.0f, 2.54f, 100.0f})
                    {
                        Scales.push_back(FormatScale(Value));
                    }
                    Scale = AddCombo(ScaleId, FARO_TEXT("Editor", "ImportarEscala", "&Escala, en centímetros por unidad del archivo:"), Scales,
                                     FormatScale(Values.Settings.UnitScale), true);
                    Describe(Scale, FARO_TEXT("Editor", "ImportarEscalaNombre", "Escala, en centímetros por unidad del archivo"),
                             FARO_TEXT("Editor", "ImportarEscalaAyuda",
                                       "100 si el archivo está en metros, como todos los glTF; 1 si está en centímetros; 0,1 en "
                                       "milímetros; 2,54 en pulgadas."));
                    AddFlag(&FAssetImportSettings::bImportMaterials, FARO_TEXT("Editor", "ImportarMateriales", "Importar &materiales y texturas"),
                             FARO_TEXT("Editor", "ImportarMaterialesAyuda", "Crea también un asset por cada material de la malla y por cada textura que usan."));
                    AddFlag(&FAssetImportSettings::bRecomputeNormals, FARO_TEXT("Editor", "ImportarNormales", "&Recalcular las normales"),
                             FARO_TEXT("Editor", "ImportarNormalesAyuda",
                                       "Ignora las normales del archivo y las calcula de nuevo. Útil si la malla se ve con sombras extrañas."));
                }
                if (Values.bHasMeshes || Values.bHasTextures)
                {
                    AddFlag(&FAssetImportSettings::bGenerateMipmaps, FARO_TEXT("Editor", "ImportarMipmaps", "&Generar mipmaps de las texturas"),
                             FARO_TEXT("Editor", "ImportarMipmapsAyuda",
                                       "Versiones reducidas de cada textura, para que no parpadee de lejos. Desactívalo solo en imágenes de interfaz."));
                }
                if (Values.bHasSounds)
                {
                    AddFlag(&FAssetImportSettings::bForceMono, FARO_TEXT("Editor", "ImportarMono", "Convertir los sonidos a m&ono"),
                             FARO_TEXT("Editor", "ImportarMonoAyuda",
                                       "Mezcla los canales en uno. Ahorra memoria en los sonidos que salen de un punto de la escena; no lo uses en la música."));
                    AddFlag(&FAssetImportSettings::bStreamOgg, FARO_TEXT("Editor", "ImportarStreaming", "Música: dejar los OGG comprimi&dos"),
                             FARO_TEXT("Editor", "ImportarStreamingAyuda",
                                       "Se descomprimen mientras suenan y ocupan unas diez veces menos memoria. Para música y sonidos largos. "
                                       "No afecta a los WAV, y con esta opción los OGG no se convierten a mono."));
                }
                AddFooter(FARO_TEXT("Editor", "ImportarAceptar", "Importar"), FARO_TEXT("Editor", "ImportarCancelar", "Cancelar"));
            }

            // El foco lo recibe el cuadro interior del combo: nombre y ayuda van en los dos.
            static void Describe(HWND Combo, const FText& Name, const FText& Help)
            {
                for (const HWND Target : {Combo, GetComboEdit(Combo)})
                {
                    AccessibilityKit::SetAccessibleName(Target, Name.ToString());
                    AccessibilityKit::SetContextHelp(Target, Help.ToString());
                }
            }

            void AddFlag(bool FAssetImportSettings::*Flag, const FText& Label, const FText& Help)
            {
                HWND Control = AddCheck(FirstCheckId + static_cast<int>(Checks.size()), Label, Values.Settings.*Flag);
                AccessibilityKit::SetContextHelp(Control, Help.ToString());
                Checks.push_back({Control, Flag});
            }

            SIZE LayoutControls() override
            {
                const SIZE Size = FFormDialog::LayoutControls();
                if (Scale != nullptr && GetFocus() != GetComboEdit(Scale))
                {
                    // Al cambiar de tamaño, el combo marca su texto aunque no tenga el foco: parecería tenerlo.
                    SendMessageW(Scale, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
                }
                return Size;
            }

            void OnControl(int /*Id*/, int Code) override
            {
                if (Code == CBN_EDITCHANGE)
                {
                    ShowProblem({});
                }
            }

            void Reject(HWND Combo, const FString& Text)
            {
                Complain(Combo, Text);
                SendMessageW(Combo, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
            }

            bool Accept() override
            {
                const FString Path = GetText(Folder).Replace("\\", "/");
                if (!IsValidFolder(Path))
                {
                    Reject(Folder, FARO_TEXT("Editor", "ImportarCarpetaMal",
                                             "La carpeta de destino no es válida. Tiene que empezar por /Game, por ejemplo /Game/Casas.")
                                       .ToString());
                    return false;
                }
                float Number = Values.Settings.UnitScale;
                if (Scale != nullptr && (!TryParseEditorNumber(GetText(Scale), Number) || Number <= 0.0f))
                {
                    Reject(Scale, FARO_TEXT("Editor", "ImportarEscalaMal", "La escala tiene que ser un número mayor que cero, por ejemplo 100 o 2,54.").ToString());
                    return false;
                }
                Values.Folder = Path;
                Values.Settings.UnitScale = Number;
                for (const FCheck& Check : Checks)
                {
                    Values.Settings.*Check.Flag = IsChecked(Check.Control);
                }
                return true;
            }

            FImportDialogValues Values;
            HWND Folder = nullptr;
            HWND Scale = nullptr; // nulo si no hay mallas
            TArray<FCheck> Checks;
        };
    }

    bool RunImportDialog(HWND Owner, FImportDialogValues& InOutValues, HFONT Font)
    {
        FImportDialog Dialog;
        return Dialog.Open(Owner, InOutValues, Font);
    }
}
