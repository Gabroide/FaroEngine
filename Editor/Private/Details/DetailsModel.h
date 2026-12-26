// DetailsModel.h — el panel Detalles sin ventanas: de la reflexión a filas editables (etapa 07A).
//
// SetActor recorre por reflexión el actor y sus componentes y crea una FILA por cada dato que se
// edita por separado: un número, una casilla, una lista de opciones… Un vector da tres filas
// ("Ubicación X", "Ubicación Y", "Ubicación Z"), una estructura da las de sus campos y una lista,
// una fila con el recuento más las de sus elementos. Las clases nuevas aparecen solas: basta con
// declarar sus propiedades con FARO_PROPERTY.
//
// Una fila no guarda punteros a los datos, sino el CAMINO hasta ellos (propiedad, índice,
// propiedad…), que se recorre en cada lectura: así sigue siendo válida aunque una lista cambie de
// tamaño y, si el actor se destruye, la referencia débil lo dice en vez de leer memoria liberada.
//
// VARIOS ACTORES (07C): las filas son las del principal que también tienen los demás (la misma
// propiedad, y en los componentes, el del mismo nombre y clase). Si sus valores difieren se lee
// "Valores múltiples"; escribir uno lo pone en todos, y los pasos (flechas) suman a cada uno el suyo.
//
// Aquí se decide también todo lo que se lee en voz alta (nombre, valor con unidad, errores), y por
// eso se puede comprobar con pruebas que ningún campo se queda sin nombre accesible.
#pragma once

#include <functional>
#include <optional>
#include <unordered_map>

#include "Containers/Array.h"
#include "GameFramework/Actor.h"
#include "Object/WeakObjectPtr.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"

namespace Faro::Editor
{
    enum class EDetailsEditor : uint8
    {
        Number,   // cuadro de edición con botones de subir y bajar
        Text,     // cuadro de edición
        Checkbox, // casilla
        Choice,   // cuadro combinado con los valores de la enumeración
        Color,    // hexadecimal y botón del selector de color
        Asset,    // ruta y botón del buscador de assets
        List,     // recuento de elementos y botones de añadir y quitar
    };

    struct FPropertyStep
    {
        const FProperty* Property = nullptr;
        int32 ArrayIndex = INDEX_NONE; // elemento de la lista, si Property es una lista
    };

    struct FDetailsRow
    {
        TWeakObjectPtr<UObject> Object;
        TArray<TWeakObjectPtr<UObject>> Others; // el mismo objeto en los demás actores seleccionados
        TArray<FPropertyStep> Path;
        int32 Component = INDEX_NONE; // 0..2 en vectores y rotaciones
        EDetailsEditor Editor = EDetailsEditor::Text;
        int32 Category = 0;
        FString Name;       // nombre accesible y etiqueta: "Ubicación X"
        FString SearchText; // normalizado (sin tildes ni mayúsculas)
        FText Unit;
        double Step = 1.0;
        std::optional<double> Min;
        std::optional<double> Max;
        bool bReadOnly = false;

        // La propiedad que se lee y se escribe (para un elemento de lista, la de los elementos).
        [[nodiscard]] const FProperty& GetLeaf() const;
    };

    struct FDetailsCategory
    {
        FString Key;   // estable entre actores de la misma clase: recuerda si está plegada
        FString Title; // "Transformación", "malla estática Malla: Representación"
    };

    struct FDetailsEditResult
    {
        bool bSuccess = false;
        bool bChanged = false;  // el valor guardado es distinto del de antes
        bool bAdjusted = false; // fuera de rango: se guardó el límite
        FString Message;        // frase completa para anunciar
    };

    // Objetos recién creados de cada clase, para saber qué valores son los de serie. Son raíces
    // del recolector mientras exista este objeto.
    class FDetailsDefaults
    {
    public:
        FDetailsDefaults() = default;
        ~FDetailsDefaults() { Reset(); }
        FDetailsDefaults(const FDetailsDefaults&) = delete;
        FDetailsDefaults& operator=(const FDetailsDefaults&) = delete;

        // Nulo si la clase no se puede construir por defecto.
        [[nodiscard]] UObject* Find(const UClass& Class);
        // El equivalente de Object en un actor recién creado: un componente que crea el constructor
        // se compara con el de ese actor (la altura de la cámara de un personaje es de serie).
        [[nodiscard]] UObject* FindFor(const UObject& Object);
        void Reset();

    private:
        std::unordered_map<const UClass*, UObject*> Objects;
    };

    // Minúsculas y sin tildes: "Rotación" y "rotacion" son lo mismo al buscar.
    [[nodiscard]] FString FoldForSearch(const FString& Text);
    // Hasta cuatro decimales, sin ceros sobrantes y con el separador del idioma: "2,5".
    [[nodiscard]] FString FormatPropertyNumber(double Value);
    // "150", "2,5", "150 centímetros", "150 cm"… La unidad es opcional; otra distinta es un error.
    [[nodiscard]] bool TryParsePropertyNumber(const FString& Text, const FText& Unit, double& OutValue);

    class FDetailsModel
    {
    public:
        void SetActor(AActor* NewActor) { SetActors({NewActor}); }
        // Como la selección del editor: el último es el principal.
        void SetActors(const TArray<AActor*>& NewActors);
        // Un objeto que no es un actor (un widget del diseñador, 12C). Accepts decide qué filas tienen sentido para él;
        // sin ella, todas.
        using FRowFilter = std::function<bool(const TArray<FPropertyStep>& Path)>;
        void SetObject(UObject* NewObject, const FRowFilter& Accepts = {});
        [[nodiscard]] UObject* GetTarget() const { return Single.Get(); }
        // Suelta también los objetos de serie: ningún puntero a clases ni propiedades queda aquí (11A).
        void Release()
        {
            SetActors({});
            Defaults.Reset();
        }
        [[nodiscard]] AActor* GetActor() const { return Actors.empty() ? nullptr : Actors.back().Get(); }
        // Los que aún existen.
        [[nodiscard]] TArray<AActor*> GetActors() const;
        // Alguno está bloqueado (World Outliner): todas las filas son de solo lectura.
        [[nodiscard]] bool IsLocked() const noexcept { return bLocked; }
        // false si algún actor desapareció, se bloqueó o cambió de componentes, o alguna lista de tamaño:
        // hay que repetir SetActors.
        [[nodiscard]] bool IsCurrent() const;

        [[nodiscard]] const TArray<FDetailsRow>& GetRows() const noexcept { return Rows; }
        [[nodiscard]] const TArray<FDetailsCategory>& GetCategories() const noexcept { return Categories; }
        // Igual entre dos actores = las mismas filas: el panel reutiliza sus controles.
        [[nodiscard]] const FString& GetSignature() const noexcept { return Signature; }

        // --- Lectura ---------------------------------------------------------------------------
        // true si los actores seleccionados no tienen todos el mismo valor.
        [[nodiscard]] bool IsMixed(const FDetailsRow& Row) const;
        // Lo que muestra el editor de la fila, con su unidad: "150 centímetros", "sí", "#FF8000".
        [[nodiscard]] FString GetValueText(const FDetailsRow& Row) const;
        [[nodiscard]] bool GetBool(const FDetailsRow& Row) const;
        [[nodiscard]] int32 GetChoice(const FDetailsRow& Row) const; // índice; INDEX_NONE si no es válido o difieren
        [[nodiscard]] TArray<FString> GetChoiceNames(const FDetailsRow& Row) const;
        [[nodiscard]] FLinearColor GetColor(const FDetailsRow& Row) const;
        [[nodiscard]] int32 GetListCount(const FDetailsRow& Row) const;

        // "Ubicación X, 150 centímetros, cuadro de edición".
        [[nodiscard]] FString DescribeRow(const FDetailsRow& Row) const;
        // Lo anterior más la explicación, el rango y el valor de serie (ayuda F1).
        [[nodiscard]] FString GetHelp(const FDetailsRow& Row) const;

        // --- Escritura ---------------------------------------------------------------------------
        // Todas avisan al objeto con PostEditChangeProperty.
        FDetailsEditResult SetFromText(const FDetailsRow& Row, const FString& Text);
        FDetailsEditResult SetBool(const FDetailsRow& Row, bool bValue);
        FDetailsEditResult SetChoice(const FDetailsRow& Row, int32 Index);
        FDetailsEditResult SetColor(const FDetailsRow& Row, const FLinearColor& Color);
        // Suma Steps pasos (pueden ser fracciones: 0,1 = paso fino; en enteros, al menos 1).
        FDetailsEditResult StepNumber(const FDetailsRow& Row, double Steps);
        FDetailsEditResult AddListElement(const FDetailsRow& Row) { return ResizeList(Row, 1); }
        FDetailsEditResult RemoveListElement(const FDetailsRow& Row) { return ResizeList(Row, -1); } // el último

        // --- Valores de serie --------------------------------------------------------------------
        [[nodiscard]] bool IsModified(const FDetailsRow& Row) const;
        FDetailsEditResult ResetToDefault(const FDetailsRow& Row);

        // Índices de las filas que cumplen la búsqueda (todas las palabras, en cualquier orden) y,
        // si se pide, que tienen un valor distinto del de serie.
        [[nodiscard]] TArray<int32> Filter(const FString& Query, bool bOnlyModified) const;

    private:
        using FOthers = TArray<TWeakObjectPtr<UObject>>;
        void AddObject(UObject& Object, const FOthers& Others, const FString& TitleSuffix, const FString& KeyPrefix);
        void AddProperty(UObject& Object, const FOthers& Others, TArray<FPropertyStep> Path, const FString& Name, int32 Category,
                         bool bReadOnly);
        // La fila de cada actor por separado, los padres antes que los actores que cuelgan de ellos:
        // al revés, poner la ubicación del padre volvería a mover al hijo.
        [[nodiscard]] static TArray<FDetailsRow> Split(const FDetailsRow& Row);
        template <typename TWrite>
        FDetailsEditResult WriteAll(const FDetailsRow& Row, const TWrite& Write) const;
        void Clear();
        void FinishRows(bool bSeveral);
        // Para IsCurrent: componentes de todos los actores y tamaño de cada lista.
        [[nodiscard]] TArray<const void*> GatherComponents() const;
        [[nodiscard]] TArray<int32> GatherListCounts() const;
        [[nodiscard]] bool IsAnyLocked() const;
        // Contenedor de la hoja del camino en Object; nulo si un índice ya no existe.
        [[nodiscard]] static void* Resolve(UObject* Object, const TArray<FPropertyStep>& Path);
        [[nodiscard]] FValue GetValue(const FDetailsRow& Row) const;
        [[nodiscard]] FString FormatValue(const FDetailsRow& Row, const void* Container) const;
        [[nodiscard]] FDetailsEditResult MakeResult(const FDetailsRow& Row, bool bChanged, bool bAdjusted) const;
        FDetailsEditResult WriteNumber(const FDetailsRow& Row, double Value);
        FDetailsEditResult StepFrom(const FDetailsRow& Row, FValue Start, double Steps);
        FDetailsEditResult WriteValue(const FDetailsRow& Row, const FValue& Value, bool bAdjusted = false);
        FDetailsEditResult ResizeList(const FDetailsRow& Row, int32 Delta);

        TArray<TWeakObjectPtr<AActor>> Actors;
        TWeakObjectPtr<UObject> Single; // o esto, o los actores
        bool bSingle = false;
        FRowFilter Filtering; // solo mientras se construyen las filas
        bool bLocked = false;
        TArray<const void*> KnownComponents; // solo para comparar direcciones, nunca se leen
        TArray<FDetailsRow> Rows;
        TArray<FDetailsCategory> Categories;
        TArray<int32> ListCounts; // al construir: elementos de cada lista en cada actor
        FString Signature;
        mutable FDetailsDefaults Defaults;
    };
}
