// TestFramework.cpp — registro y ejecución de pruebas (ver TestFramework.h).
#include "TestFramework.h"

#include <cstdio>
#include <vector>

namespace Faro::Tests
{
    namespace
    {
        struct FTestCase
        {
            const char* Name;
            FTestFunction Function;
            const char* File;
            int32 Line;
        };

        // Función con variable estática: las pruebas se registran desde inicializadores globales
        // de varios .cpp, y así la lista existe antes que cualquiera de ellos la use.
        std::vector<FTestCase>& GetTests()
        {
            static std::vector<FTestCase> Tests;
            return Tests;
        }

        const FTestCase* CurrentTest = nullptr;
        int32 CurrentFailures = 0;

        std::string_view GetFileName(const char* Path)
        {
            const std::string_view FullPath = Path != nullptr ? Path : "";
            const size_t Slash = FullPath.find_last_of("\\/");
            return Slash == std::string_view::npos ? FullPath : FullPath.substr(Slash + 1);
        }
    }

    bool RegisterTest(const char* Name, FTestFunction Function, const char* File, int32 Line)
    {
        GetTests().push_back({Name, Function, File, Line});
        return true;
    }

    void ReportFailure(const char* File, int32 Line, const std::string& Description)
    {
        ++CurrentFailures;
        std::printf("Fallo en la prueba %s, archivo %.*s, línea %d. %s\n", CurrentTest != nullptr ? CurrentTest->Name : "?",
                    static_cast<int>(GetFileName(File).size()), GetFileName(File).data(), Line, Description.c_str());
    }

    FTestRunResult RunTests(std::string_view Filter, bool bQuiet)
    {
        FTestRunResult Result;
        for (const FTestCase& Test : GetTests())
        {
            if (!Filter.empty() && std::string_view(Test.Name).find(Filter) == std::string_view::npos)
            {
                continue;
            }
            CurrentTest = &Test;
            CurrentFailures = 0;
            Test.Function();
            ++Result.TestsRun;
            if (CurrentFailures > 0)
            {
                ++Result.TestsFailed;
            }
            else if (!bQuiet)
            {
                std::printf("Correcta: %s\n", Test.Name);
            }
        }
        CurrentTest = nullptr;
        return Result;
    }
}
