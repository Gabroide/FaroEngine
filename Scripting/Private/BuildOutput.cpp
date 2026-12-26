// BuildOutput.cpp — ver BuildOutput.h.
//
// Se analiza a mano y no con std::regex: un error de plantillas puede ocupar varios KB en una línea
// y la expresión regular de la biblioteca estándar agota la pila con textos así.
#include "BuildOutput.h"

#include <algorithm>
#include <charconv>

#include "String/Text.h"

namespace Faro::Scripting
{
    namespace
    {
        std::string_view Trim(std::string_view Text)
        {
            const size_t First = Text.find_first_not_of(" \t\r\n");
            return First == std::string_view::npos ? std::string_view() : Text.substr(First, Text.find_last_not_of(" \t\r\n") - First + 1);
        }

        bool IsDigit(char Character) { return Character >= '0' && Character <= '9'; }

        // "12,5" o "12": falso si no es una posición.
        bool ParsePosition(std::string_view Text, int32& OutLine, int32& OutColumn)
        {
            if (Text.empty() || !std::all_of(Text.begin(), Text.end(), [](char C) { return IsDigit(C) || C == ','; }))
            {
                return false;
            }
            const char* const End = Text.data() + Text.size();
            const auto [Next, Problem] = std::from_chars(Text.data(), End, OutLine);
            if (Problem != std::errc())
            {
                return false;
            }
            if (Next != End)
            {
                std::from_chars(Next + 1, End, OutColumn);
            }
            return true;
        }

        FString MakeRelative(std::string_view File, const std::filesystem::path& Folder)
        {
            const std::filesystem::path Path(FString(File).ToWide());
            if (!Path.is_absolute() || Folder.empty())
            {
                return FString(File);
            }
            const std::filesystem::path Relative = Path.lexically_relative(Folder);
            // Fuera del proyecto (una cabecera del motor) se deja la ruta completa.
            return Relative.empty() || *Relative.begin() == L".." ? FString(File) : FString::FromWide(Relative.wstring());
        }
        // "Origen : [fatal ]error|warning [Código]: Mensaje". Kind es ": error" o ": warning".
        std::optional<FBuildDiagnostic> ParseLine(std::string_view Line, std::string_view Kind, const std::filesystem::path& ProjectFolder);
    }

    std::optional<FBuildDiagnostic> ParseBuildError(std::string_view Line, const std::filesystem::path& ProjectFolder)
    {
        return ParseLine(Line, ": error", ProjectFolder);
    }

    namespace
    {
        std::optional<FBuildDiagnostic> ParseLine(std::string_view Line, std::string_view Kind, const std::filesystem::path& ProjectFolder)
        {
            Line = Trim(Line);
            // "3>": número del proyecto cuando se compilan varios a la vez.
            size_t Digits = 0;
            while (Digits < Line.size() && IsDigit(Line[Digits]))
            {
                ++Digits;
            }
            if (Digits > 0 && Digits < Line.size() && Line[Digits] == '>')
            {
                Line = Trim(Line.substr(Digits + 1));
            }

            // Se busca la primera aparición: el propio mensaje
            // puede contener la palabra "error".
            size_t Start = std::string_view::npos;
            size_t Length = 0;
            for (const std::string_view Mark : {Kind, std::string_view(": fatal error")})
            {
                const size_t Found = Line.find(Mark);
                const size_t After = Found + Mark.size();
                if (Found != std::string_view::npos && Found < Start && After < Line.size() && (Line[After] == ' ' || Line[After] == ':'))
                {
                    Start = Found;
                    Length = Mark.size();
                }
            }
            if (Start == std::string_view::npos)
            {
                return std::nullopt;
            }
            const std::string_view Rest = Line.substr(Start + Length);
            const size_t Colon = Rest.find(':');
            if (Colon == std::string_view::npos)
            {
                return std::nullopt;
            }
            const std::string_view Code = Trim(Rest.substr(0, Colon));
            if (Code.find(' ') != std::string_view::npos)
            {
                return std::nullopt; // texto corrido, no un código
            }

            FBuildDiagnostic Result;
            Result.Code = FString(Code);
            std::string_view Message = Trim(Rest.substr(Colon + 1));
            // MSBuild añade el proyecto entre corchetes al final: no aporta nada y es largo de oír.
            if (Message.ends_with("proj]"))
            {
                if (const size_t Bracket = Message.rfind(" ["); Bracket != std::string_view::npos)
                {
                    Message = Trim(Message.substr(0, Bracket));
                }
            }
            Result.Message = FString(Message);

            std::string_view Origin = Trim(Line.substr(0, Start));
            if (Origin.ends_with(')'))
            {
                const size_t Open = Origin.rfind('(');
                if (Open != std::string_view::npos &&
                    ParsePosition(Origin.substr(Open + 1, Origin.size() - Open - 2), Result.Line, Result.Column))
                {
                    Origin = Trim(Origin.substr(0, Open));
                }
            }
            Result.File = MakeRelative(Origin, ProjectFolder);
            return Result;
        }
    }

    TArray<FBuildDiagnostic> ParseBuildErrors(std::string_view Log, const std::filesystem::path& ProjectFolder)
    {
        TArray<FBuildDiagnostic> Errors;
        TArray<FBuildDiagnostic> Warnings;
        TArray<FBuildDiagnostic> Generic; // "un aviso se trata como error"
        bool bWarningsAreErrors = false;
        if (Log.starts_with("\xEF\xBB\xBF"))
        {
            Log.remove_prefix(3);
        }
        while (!Log.empty())
        {
            const size_t End = Log.find('\n');
            const std::string_view Line = Log.substr(0, End);
            // Una cabecera con un error lo repite por cada .cpp que la incluye.
            const auto Add = [](TArray<FBuildDiagnostic>& List, std::optional<FBuildDiagnostic> Found) {
                if (Found && std::find(List.begin(), List.end(), *Found) == List.end())
                {
                    List.push_back(std::move(*Found));
                }
            };
            if (std::optional<FBuildDiagnostic> Error = ParseBuildError(Line, ProjectFolder))
            {
                const bool bFromWarning = Error->Code == FString("C2220") || Error->Code == FString("LNK1218");
                bWarningsAreErrors = bWarningsAreErrors || bFromWarning;
                Add(bFromWarning ? Generic : Errors, std::move(Error));
            }
            else
            {
                Add(Warnings, ParseLine(Line, ": warning", ProjectFolder));
            }
            Log.remove_prefix(End == std::string_view::npos ? Log.size() : End + 1);
        }
        if (bWarningsAreErrors)
        {
            const TArray<FBuildDiagnostic>& Cause = Warnings.empty() ? Generic : Warnings;
            Errors.insert(Errors.end(), Cause.begin(), Cause.end());
        }
        return Errors;
    }

    FString DescribeBuildError(const FBuildDiagnostic& Error)
    {
        FString Where = Error.File;
        if (Error.Line > 0 && Error.Column > 0)
        {
            Where = FormatText(FARO_TEXT("Scripting", "ErrorLineaColumna", "{}, línea {}, columna {}"), Error.File, Error.Line, Error.Column);
        }
        else if (Error.Line > 0)
        {
            Where = FormatText(FARO_TEXT("Scripting", "ErrorLinea", "{}, línea {}"), Error.File, Error.Line);
        }
        const FString Text = Where.IsEmpty() ? Error.Message : FString::Printf("{}: {}", Where, Error.Message);
        return Error.Code.IsEmpty() ? Text : FString::Printf("{} ({})", Text, Error.Code);
    }
}
