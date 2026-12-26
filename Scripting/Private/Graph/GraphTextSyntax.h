// GraphTextSyntax.h — lo que comparten quien escribe el texto de un grafo y quien lo lee.
#pragma once

#include <string>
#include <string_view>

#include "Graph/Graph.h"

namespace Faro::Scripting::GraphText
{
    // Minúsculas y sin tildes: «Sí», «si» y «SÍ» son la misma palabra.
    [[nodiscard]] std::string Fold(std::string_view Word);
    // ¿Tiene significado propio? Un nombre igual se escribe entre comillas simples.
    [[nodiscard]] bool IsReserved(std::string_view FoldedWord);
    [[nodiscard]] bool IsNameStart(char Character);
    [[nodiscard]] bool IsNameCharacter(char Character);
    // bAnyWord: donde solo puede ir un nombre (tras un punto, antes de dos puntos) no hay palabras reservadas.
    [[nodiscard]] FString WriteName(FName Name, bool bAnyWord = false);
    [[nodiscard]] FString WriteString(std::string_view Text, char Quote = '"');
    [[nodiscard]] FString WriteType(const FGraphType& Type);
    [[nodiscard]] bool ReadType(std::string_view FoldedWord, EGraphType& Out);
    // Con todas las cifras necesarias para recuperar el mismo valor.
    [[nodiscard]] FString WriteValue(const FGraphValue& Value, EGraphType Type);
    // La clase que declara la función, buscando desde ClassName hacia sus bases. None si no hay.
    [[nodiscard]] FName FindDeclaringClass(FName ClassName, FName FunctionName);
}
