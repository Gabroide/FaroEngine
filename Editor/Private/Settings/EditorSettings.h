// EditorSettings.h — los ajustes vistos por la reflexión (etapa 14B).
//
// Las preferencias del editor y los ajustes del proyecto son estructuras que se guardan en JSON. Envueltas en un objeto, el
// mismo modelo que llena el panel Detalles (FDetailsModel) da sus filas, nombres, ayudas, límites y buscador: un ajuste nuevo
// aparece en el diálogo con solo declararlo.
#pragma once

#include <string>
#include <vector>

#include "Containers/Array.h"
#include "Object/Object.h"
#include "Preferences/EditorPreferences.h"
#include "Project/ProjectFile.h"

namespace Faro::Editor
{
    class UEditorSettings : public UObject
    {
        FARO_CLASS(UEditorSettings, UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UEditorSettings", "preferencias del editor"),
                           FARO_TEXT("Tipos", "UEditorSettings.Description", "Cómo se ve, se oye y se maneja el editor."))
    public:
        FARO_PROPERTY("Preferencias", FEditorPreferences, Values, .InlineByCategory());
    };

    class UProjectSettings : public UObject
    {
        FARO_CLASS(UProjectSettings, UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UProjectSettings", "ajustes del proyecto"),
                           FARO_TEXT("Tipos", "UProjectSettings.Description", "Cómo se llama el juego, con qué nivel empieza y cómo es su ventana."))
    public:
        FARO_PROPERTY("Proyecto", FProjectFile, Values, .InlineByCategory());
    };

    // Uno de los anteriores, vivo mientras dure el diálogo.
    template <typename T>
    class TSettingsObject
    {
    public:
        TSettingsObject() : Object(NewObject<T>()) { Object->AddToRoot(); }
        ~TSettingsObject() { Object->RemoveFromRoot(); }
        TSettingsObject(const TSettingsObject&) = delete;
        TSettingsObject& operator=(const TSettingsObject&) = delete;
        [[nodiscard]] T* Get() const noexcept { return Object; }
        T* operator->() const noexcept { return Object; }

    private:
        T* Object = nullptr;
    };

    // Un valor que se elige de una lista aunque la propiedad sea un texto o un número: Value es lo que se escribe en ella.
    struct FSettingChoice
    {
        FString Value;
        FString Label;
    };

    // Vacía si la propiedad no se elige de una lista. Faces: las familias de letra instaladas.
    [[nodiscard]] TArray<FSettingChoice> GetEditorSettingChoices(const FProperty& Property, const std::vector<std::wstring>& Faces);
    [[nodiscard]] TArray<FSettingChoice> GetProjectSettingChoices(const FProperty& Property, const TArray<FString>& Levels);
}
