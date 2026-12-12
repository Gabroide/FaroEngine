// GameplayTags.h — etiquetas jerárquicas: "Estado.Aturdido", "Dano.Fuego", "Objeto.Llave.Roja".
//
// Por qué etiquetas y no booleanos o enums: el juego necesita preguntar cosas como "¿es daño
// elemental?" sin conocer todos los tipos de daño que existirán. Con jerarquía, "Dano.Fuego" y
// "Dano.Hielo" CUMPLEN "Dano" automáticamente; añadir "Dano.Rayo" no obliga a tocar el código que
// pregunta por "Dano". Y al ser texto, los diseñadores las crean sin recompilar.
//
// Reglas de nombre: segmentos de letras, dígitos o guion bajo separados por puntos, sin espacios ni
// segmentos vacíos ("Dano..Fuego" o ".Dano" no valen). Como FName, no distingue mayúsculas.
//
// Registro: FGameplayTagsManager guarda las etiquetas conocidas (registrar "A.B.C" registra también
// "A" y "A.B") con un nombre legible y una descripción para el editor y los lectores de pantalla.
// RequestTag devuelve una etiqueta inválida (y avisa) si el nombre no está registrado: así una
// errata en el código ("Estado.Atrudido") se descubre en vez de no coincidir nunca en silencio.
//
//   FGameplayTagsManager::Get().RegisterTag("Estado.Aturdido", FARO_TEXT(...), FARO_TEXT(...));
//   FGameplayTag Aturdido = FGameplayTag::RequestTag("Estado.Aturdido");
//   Aturdido.MatchesTag(FGameplayTag::RequestTag("Estado"));   // verdadero
//   Contenedor.HasTag(Estado);                                  // verdadero si tiene Estado o un hijo
//
// Ambos tipos son structs reflejados (FARO_STRUCT): se pueden usar como propiedades y se guardan
// en los niveles.
#pragma once

#include <map>
#include <string_view>

#include "Containers/Array.h"
#include "Json/Json.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"
#include "String/Name.h"
#include "String/Text.h"

namespace Faro
{
    struct FGameplayTag
    {
        FARO_STRUCT(FGameplayTag)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "FGameplayTag", "etiqueta de juego"),
                           FARO_TEXT("Tipos", "FGameplayTag.Description",
                                     "Etiqueta jerárquica como Estado.Aturdido. Una etiqueta cumple a todas sus etiquetas padre."))
    public:
        FARO_PROPERTY("Etiqueta", FName, TagName,
                      .Tooltip(FARO_TEXT("Etiquetas", "TagName.Tooltip", "Nombre completo de la etiqueta, con puntos entre niveles.")));

        FGameplayTag() = default;

        // Etiqueta registrada con ese nombre; inválida (y aviso) si no existe.
        [[nodiscard]] static FGameplayTag RequestTag(std::string_view Name, bool bWarnIfNotFound = true);

        [[nodiscard]] bool IsValid() const noexcept { return !TagName.IsNone(); }
        [[nodiscard]] FName GetTagName() const noexcept { return TagName; }
        [[nodiscard]] FString ToString() const { return TagName.ToString(); }

        // "A.B.C".MatchesTag("A.B") → verdadero: es ella misma o una de sus descendientes.
        [[nodiscard]] bool MatchesTag(const FGameplayTag& Other) const;
        [[nodiscard]] bool MatchesTagExact(const FGameplayTag& Other) const noexcept { return IsValid() && TagName == Other.TagName; }
        // "A.B.C" → "A.B"; inválida si no tiene padre.
        [[nodiscard]] FGameplayTag RequestDirectParent() const;
        // Nº de segmentos: "A.B.C" → 3.
        [[nodiscard]] int32 GetDepth() const;

        // Nombre legible y descripción del registro (o el propio nombre si no los tiene).
        [[nodiscard]] FText GetDisplayName() const;
        [[nodiscard]] FText GetDescription() const;

        friend bool operator==(const FGameplayTag& A, const FGameplayTag& B) noexcept { return A.TagName == B.TagName; }

    private:
        friend class FGameplayTagsManager;
        explicit FGameplayTag(FName InName) : TagName(InName) {}
    };

    struct FGameplayTagContainer
    {
        FARO_STRUCT(FGameplayTagContainer)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "FGameplayTagContainer", "lista de etiquetas"),
                           FARO_TEXT("Tipos", "FGameplayTagContainer.Description",
                                     "Conjunto de etiquetas de juego sin repetir. Se le pregunta si tiene alguna o todas."))
    public:
        FARO_PROPERTY("Etiquetas", TArray<FGameplayTag>, Tags,
                      .Tooltip(FARO_TEXT("Etiquetas", "Tags.Tooltip", "Etiquetas de la lista.")));

        // Falso si no es válida o ya estaba.
        bool AddTag(const FGameplayTag& Tag);
        bool RemoveTag(const FGameplayTag& Tag);
        void Reset() noexcept { Tags.clear(); }

        // ¿Alguna etiqueta de la lista cumple Tag? (Con jerarquía: tener "A.B" cumple "A".)
        [[nodiscard]] bool HasTag(const FGameplayTag& Tag) const;
        [[nodiscard]] bool HasTagExact(const FGameplayTag& Tag) const;
        // Vacío: HasAny es falso y HasAll es verdadero (como en Unreal y en lógica de conjuntos).
        [[nodiscard]] bool HasAny(const FGameplayTagContainer& Other) const;
        [[nodiscard]] bool HasAll(const FGameplayTagContainer& Other) const;
        [[nodiscard]] bool HasAnyExact(const FGameplayTagContainer& Other) const;
        [[nodiscard]] bool HasAllExact(const FGameplayTagContainer& Other) const;

        [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Tags.size()); }
        [[nodiscard]] bool IsEmpty() const noexcept { return Tags.empty(); }
        // "Estado.Aturdido, Dano.Fuego" (para registros y para leer en voz alta).
        [[nodiscard]] FString ToString() const;
    };

    class FGameplayTagsManager
    {
    public:
        [[nodiscard]] static FGameplayTagsManager& Get();

        // Registra la etiqueta y sus padres. Falso (y aviso) si el nombre no es válido.
        bool RegisterTag(std::string_view Name, FText DisplayName = FText(), FText Description = FText());
        // Formato: { "Tags": [ { "Name": "Estado.Aturdido", "DisplayName": "...", "Description": "..." } ] }
        // (DisplayName y Description opcionales; son texto sin traducir del proyecto). Devuelve
        // cuántas registró; OutError explica la primera entrada que falle (las demás se cargan).
        int32 RegisterTagsFromJson(const FJsonValue& Json, FString* OutError = nullptr);

        [[nodiscard]] bool IsRegistered(FName Name) const;
        [[nodiscard]] FGameplayTag RequestTag(std::string_view Name, bool bWarnIfNotFound = true) const;
        // Todas las registradas, en orden alfabético (padres antes que hijos).
        [[nodiscard]] TArray<FGameplayTag> GetAllTags() const;
        // Hijos directos o todos los descendientes.
        [[nodiscard]] TArray<FGameplayTag> GetChildTags(const FGameplayTag& Parent, bool bRecursive) const;

        [[nodiscard]] FText GetDisplayName(const FGameplayTag& Tag) const;
        [[nodiscard]] FText GetDescription(const FGameplayTag& Tag) const;

        // Para pruebas: olvida todas las etiquetas.
        void Clear() { Entries.clear(); }

        [[nodiscard]] static bool IsValidTagName(std::string_view Name);

    private:
        struct FEntry
        {
            FName Name; // Con la grafía con que se registró por primera vez.
            FText DisplayName;
            FText Description;
        };
        [[nodiscard]] const FEntry* FindEntry(FName Name) const;
        // Clave: nombre completo en minúsculas. std::map: orden alfabético estable para el editor.
        std::map<FString, FEntry> Entries;
    };
}
