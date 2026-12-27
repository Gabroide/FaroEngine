// TransformDialog.cpp — ver TransformDialog.h. Desde la 15B, un FFormDialog: el error se ve además de oírse, el foco
// lleva su marco y, si con letra grande no cabe en la pantalla, se desplaza.
#include "Dialogs/TransformDialog.h"

#include "Dialogs/FormDialog.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int FieldCount = 9;
        constexpr int FirstEditId = 201;

        float* ValueSlot(FTransformDialogValues& Values, int Index)
        {
            float* Slots[FieldCount] = {&Values.Location.X, &Values.Location.Y, &Values.Location.Z,
                                        &Values.Rotation.Pitch, &Values.Rotation.Yaw, &Values.Rotation.Roll,
                                        &Values.Scale.X, &Values.Scale.Y, &Values.Scale.Z};
            return Slots[Index];
        }

        // Sin decimales que se pierdan: si el valor real tiene más precisión que la que se muestra, se escribe
        // completo (así aceptar sin tocar nada no mueve el actor).
        FString FormatExact(float Value)
        {
            const FString Short = FormatEditorNumber(Value);
            float Shown = 0.0f;
            if (TryParseEditorNumber(Short, Shown) && FMath::Abs(Shown - Value) > 1.e-4f)
            {
                return FString::Printf("{:.4f}", Value).Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View());
            }
            return Short;
        }

        class FTransformDialog final : public FFormDialog
        {
        public:
            bool Open(HWND Owner, const FString& Subject, FTransformDialogValues& InOutValues, HFONT InFont)
            {
                Values = InOutValues;
                Intro = FormatText(FARO_TEXT("Editor", "TransformacionIntro",
                                             "Valores exactos de {}. Usa coma o punto para los decimales; Intro acepta y Esc cancela."),
                                   Subject);
                const FString Title = FString::Printf("{}: {}", FARO_TEXT("Editor", "TransformacionTitulo", "Transformación exacta").ToString(), Subject);
                if (!Run(Owner, InFont, Title, Intro))
                {
                    return false;
                }
                InOutValues = Values;
                return true;
            }

        private:
            void CreateControls() override
            {
                SetDescription(Intro);
                const FText Centimeters = FARO_TEXT("Editor", "UnidadCentimetros", "centímetros");
                const FText Degrees = FARO_TEXT("Editor", "UnidadGrados", "grados");
                const FText Times = FARO_TEXT("Editor", "UnidadVeces", "veces");
                struct FFieldInfo
                {
                    FText Label; // visible, con letra de acceso
                    FText Name;  // sin ella, para el lector y los errores
                    FText Unit;
                };
                const FFieldInfo Infos[FieldCount] = {
                    {FARO_TEXT("Editor", "TrPosX", "Posición &X:"), FARO_TEXT("Editor", "TrPosXNombre", "Posición X"), Centimeters},
                    {FARO_TEXT("Editor", "TrPosY", "Posición &Y:"), FARO_TEXT("Editor", "TrPosYNombre", "Posición Y"), Centimeters},
                    {FARO_TEXT("Editor", "TrPosZ", "Posición &Z:"), FARO_TEXT("Editor", "TrPosZNombre", "Posición Z"), Centimeters},
                    {FARO_TEXT("Editor", "TrCabeceo", "&Cabeceo (eje Y):"), FARO_TEXT("Editor", "TrCabeceoNombre", "Cabeceo"), Degrees},
                    {FARO_TEXT("Editor", "TrGuinada", "&Guiñada (eje Z):"), FARO_TEXT("Editor", "TrGuinadaNombre", "Guiñada"), Degrees},
                    {FARO_TEXT("Editor", "TrAlabeo", "A&labeo (eje X):"), FARO_TEXT("Editor", "TrAlabeoNombre", "Alabeo"), Degrees},
                    {FARO_TEXT("Editor", "TrEscX", "&Escala en X:"), FARO_TEXT("Editor", "TrEscXNombre", "Escala en X"), Times},
                    {FARO_TEXT("Editor", "TrEscY", "Esc&ala en Y:"), FARO_TEXT("Editor", "TrEscYNombre", "Escala en Y"), Times},
                    {FARO_TEXT("Editor", "TrEscZ", "Escala e&n Z:"), FARO_TEXT("Editor", "TrEscZNombre", "Escala en Z"), Times},
                };
                for (int Index = 0; Index < FieldCount; ++Index)
                {
                    const FFieldInfo& Info = Infos[Index];
                    Names[Index] = Info.Name.ToString();
                    // La unidad, a la vista en la etiqueta: "Posición X, en centímetros:".
                    const FString Visible = FormatText(FARO_TEXT("Editor", "TrCampoConUnidad", "{}, en {}"), Info.Label.ToString().Replace(":", ""), Info.Unit.ToString());
                    Edits[Index] = AddEdit(FirstEditId + Index, FText::AsCultureInvariant(FString::Printf("{}:", Visible)), FormatExact(*ValueSlot(Values, Index)));
                    AccessibilityKit::SetAccessibleName(Edits[Index], FormatText(FARO_TEXT("Editor", "TrCampoConUnidad", "{}, en {}"), Names[Index], Info.Unit.ToString()));
                }
                AddFooter();
            }

            bool Accept() override
            {
                FTransformDialogValues Result = Values;
                for (int Index = 0; Index < FieldCount; ++Index)
                {
                    float Value = 0.0f;
                    if (!TryParseEditorNumber(GetText(Edits[Index]), Value))
                    {
                        Reject(Index, FormatText(FARO_TEXT("Editor", "TransformacionNoNumero", "{} no es un número. Escribe, por ejemplo, 150 o 2,5."), Names[Index]));
                        return false;
                    }
                    if (Index >= 6 && Value < MinNudgeScale)
                    {
                        // Escala cero o negativa: la malla desaparecería o se daría la vuelta.
                        Reject(Index, FormatText(FARO_TEXT("Editor", "TransformacionEscalaMinima", "{} tiene que ser mayor que cero (como mínimo {})."),
                                                 Names[Index], FormatEditorNumber(MinNudgeScale)));
                        return false;
                    }
                    *ValueSlot(Result, Index) = Value;
                }
                Values = Result;
                return true;
            }

            void Reject(int Index, const FString& Text)
            {
                Complain(Edits[Index], Text);
                SendMessageW(Edits[Index], EM_SETSEL, 0, -1); // escribir sustituye lo que estaba mal
            }

            FTransformDialogValues Values;
            FString Intro;
            FString Names[FieldCount];
            HWND Edits[FieldCount] = {};
        };
    }

    bool RunTransformDialog(HWND Owner, const FString& Subject, FTransformDialogValues& InOutValues, HFONT Font)
    {
        FTransformDialog Dialog;
        return Dialog.Open(Owner, Subject, InOutValues, Font);
    }
}
