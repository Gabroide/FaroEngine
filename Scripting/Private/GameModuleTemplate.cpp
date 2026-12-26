// GameModuleTemplate.cpp — ver GameModuleTemplate.h.
//
// Las plantillas usan @NOMBRE@, @MOTOR@ (ruta relativa a la raíz del motor, acabada en \) y @GUID@.
#include "GameModuleTemplate.h"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "Guid.h"
#include "String/Text.h"

namespace Faro::Scripting
{
    namespace
    {
        constexpr const char* ProjectTemplate = R"xml(<?xml version="1.0" encoding="utf-8"?>
<!--
  @NOMBRE@.vcxproj: código C++ del juego. Es una DLL que el editor de Faro carga y recarga sin cerrarse
  (Ctrl+Alt+F11). Se puede editar a mano o desde Visual Studio.
-->
<Project DefaultTargets="Build" ToolsVersion="4.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup Label="ProjectConfigurations">
    <ProjectConfiguration Include="Debug|x64">
      <Configuration>Debug</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
    <ProjectConfiguration Include="Development|x64">
      <Configuration>Development</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
    <ProjectConfiguration Include="Release|x64">
      <Configuration>Release</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
  </ItemGroup>
  <PropertyGroup Label="Globals">
    <VCProjectVersion>18.0</VCProjectVersion>
    <ProjectGuid>{@GUID@}</ProjectGuid>
    <RootNamespace>@NOMBRE@</RootNamespace>
    <Keyword>Win32Proj</Keyword>
    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>
    <!-- Programa que cargará la DLL: enlaza contra Editor.lib, que tiene la API del motor. -->
    <FaroHost Condition="'$(FaroHost)'==''">Editor</FaroHost>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
  <PropertyGroup Label="Configuration">
    <ConfigurationType>DynamicLibrary</ConfigurationType>
    <PlatformToolset>v145</PlatformToolset>
    <CharacterSet>Unicode</CharacterSet>
    <UseDebugLibraries Condition="'$(Configuration)'=='Debug'">true</UseDebugLibraries>
    <UseDebugLibraries Condition="'$(Configuration)'!='Debug'">false</UseDebugLibraries>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.props" />
  <ImportGroup Label="PropertySheets">
    <!-- Las mismas reglas de compilación que el motor: comparten clases y tienen que coincidir. -->
    <Import Project="@MOTOR@Faro.props" />
  </ImportGroup>
  <PropertyGroup>
    <!-- Los binarios del juego, en su propia carpeta y no con los del motor. -->
    <OutDir>$(ProjectDir)Binaries\$(Platform)\$(Configuration)\</OutDir>
    <IntDir>$(ProjectDir)Intermediate\$(Platform)\$(Configuration)\</IntDir>
  </PropertyGroup>
  <ItemDefinitionGroup>
    <ClCompile>
      <PreprocessorDefinitions>FARO_GAME_MODULE=1;%(PreprocessorDefinitions)</PreprocessorDefinitions>
      <DiagnosticsFormat>Column</DiagnosticsFormat>
      <AdditionalIncludeDirectories>$(ProjectDir)Source;$(FaroRoot)Core\Public;$(FaroRoot)Platform\Public;$(FaroRoot)Renderer\Public;$(FaroRoot)Audio\Public;$(FaroRoot)Physics\Public;$(FaroRoot)Engine\Public;$(FaroRoot)Scripting\Public;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
    <Link>
      <SubSystem>Windows</SubSystem>
      <AdditionalLibraryDirectories>$(FaroRoot)Binaries\$(Platform)\$(Configuration);%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>
      <AdditionalDependencies>$(FaroHost).lib;%(AdditionalDependencies)</AdditionalDependencies>
    </Link>
  </ItemDefinitionGroup>
  <!-- Todo lo que haya en Source se compila: para añadir una clase basta con crear sus archivos ahí. -->
  <ItemGroup>
    <ClInclude Include="Source\**\*.h" />
    <ClCompile Include="Source\**\*.cpp" />
  </ItemGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.targets" />
</Project>
)xml";

        constexpr const char* SolutionTemplate = R"sln(Microsoft Visual Studio Solution File, Format Version 12.00
# Visual Studio Version 18
VisualStudioVersion = 18.0.0.0
MinimumVisualStudioVersion = 10.0.40219.1
Project("{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}") = "@NOMBRE@", "@NOMBRE@.vcxproj", "{@GUID@}"
EndProject
Global
	GlobalSection(SolutionConfigurationPlatforms) = preSolution
		Debug|x64 = Debug|x64
		Development|x64 = Development|x64
		Release|x64 = Release|x64
	EndGlobalSection
	GlobalSection(ProjectConfigurationPlatforms) = postSolution
		{@GUID@}.Debug|x64.ActiveCfg = Debug|x64
		{@GUID@}.Debug|x64.Build.0 = Debug|x64
		{@GUID@}.Development|x64.ActiveCfg = Development|x64
		{@GUID@}.Development|x64.Build.0 = Development|x64
		{@GUID@}.Release|x64.ActiveCfg = Release|x64
		{@GUID@}.Release|x64.Build.0 = Release|x64
	EndGlobalSection
EndGlobal
)sln";

        constexpr const char* ModuleTemplate = R"cpp(// @NOMBRE@Module.cpp — presenta este módulo al editor. Tiene que haber uno, y solo uno, por juego.
#include "GameModule.h"

FARO_IMPLEMENT_GAME_MODULE()
)cpp";

        constexpr const char* HeaderTemplate = R"cpp(// FaroGiratorio.h — actor de ejemplo: un faro que gira.
//
// Para probar la recarga: cambia algo (la velocidad de serie, el nombre, añade otra propiedad…),
// guarda y pulsa Ctrl+Alt+F11 en el editor. Los faros que ya estén en el nivel conservan los valores
// que hayas cambiado en Detalles; los demás toman los valores nuevos.
#pragma once

#include "GameFramework/Actor.h"
#include "PropertyUnits.h"

namespace Faro
{
    class AFaroGiratorio : public AActor
    {
        FARO_CLASS(AFaroGiratorio, AActor)
        // Cómo se llama y qué es, para el editor y para los lectores de pantalla.
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "AFaroGiratorio", "faro giratorio"),
                           FARO_TEXT("Tipos", "AFaroGiratorio.Description", "Un faro que gira sobre sí mismo mientras se juega."))
    public:
        AFaroGiratorio();

        // Se llama en cada fotograma mientras se juega. DeltaSeconds: lo que ha durado el anterior.
        void Tick(float DeltaSeconds) override;

        // Aparece sola en el panel Detalles.
        FARO_PROPERTY("Giro", float, SpinSpeed,
                      .DisplayName(FARO_TEXT("AFaroGiratorio", "SpinSpeed", "Velocidad de giro"))
                          .Units(PropertyUnits::DegreesPerSecond())) = 45.0f;
    };
}
)cpp";

        constexpr const char* SourceTemplate = R"cpp(// FaroGiratorio.cpp — ver FaroGiratorio.h.
#include "FaroGiratorio.h"

#include "Components/StaticMeshComponent.h"

namespace Faro
{
    // Registra la clase al cargar el módulo: sin esta línea el editor no la conoce.
    FARO_IMPLEMENT_CLASS(AFaroGiratorio);

    AFaroGiratorio::AFaroGiratorio()
    {
        auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>("Malla");
        Mesh->SetMeshPath("Meshes/Muestra.gltf");
        SetRootComponent(Mesh);
    }

    void AFaroGiratorio::Tick(float DeltaSeconds)
    {
        Super::Tick(DeltaSeconds);
        FRotator NewRotation = GetActorRotation();
        NewRotation.Yaw += SpinSpeed * DeltaSeconds;
        SetActorRotation(NewRotation);
    }
}
)cpp";

        std::string Fill(std::string Text, std::string_view Key, std::string_view Value)
        {
            for (size_t Found = Text.find(Key); Found != std::string::npos; Found = Text.find(Key, Found + Value.size()))
            {
                Text.replace(Found, Key.size(), Value);
            }
            return Text;
        }

        bool Fail(FString* OutError, const FString& Error)
        {
            if (OutError != nullptr)
            {
                *OutError = Error;
            }
            return false;
        }
    }

    FString CheckGameModuleName(const FString& Name)
    {
        const std::string_view Text = Name.View();
        const auto IsLetter = [](char C) { return (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z'); };
        const auto IsValid = [&](char C) { return IsLetter(C) || (C >= '0' && C <= '9') || C == '_'; };
        if (Text.empty() || Text.size() > 32 || !IsLetter(Text.front()) || !std::all_of(Text.begin(), Text.end(), IsValid))
        {
            return FARO_TEXT("Scripting", "NombreNoValido",
                             "El nombre tiene que empezar por una letra y llevar solo letras sin tilde, números y guiones bajos; como mucho, 32.")
                .ToString();
        }
        // Los del motor (su .lib se confundiría con la del juego) y los que Windows reserva para dispositivos.
        static constexpr std::string_view Reserved[] = {"core", "platform", "renderer", "audio", "physics", "engine", "scripting",
                                                        "accessibilitykit", "editor", "runtime", "tests", "thirdparty", "con", "prn",
                                                        "aux", "nul"};
        const FString Lower = Name.ToLower();
        const std::string_view View = Lower.View();
        const bool bPort = View.size() == 4 && (View.starts_with("com") || View.starts_with("lpt"));
        if (bPort || std::find(std::begin(Reserved), std::end(Reserved), View) != std::end(Reserved))
        {
            return FormatText(FARO_TEXT("Scripting", "NombreReservado", "{} es un nombre reservado. Elige otro."), Name);
        }
        return FString();
    }

    bool CreateGameModule(const std::filesystem::path& Folder, const FString& Name, const std::filesystem::path& EngineRoot, FString* OutError)
    {
        if (const FString Problem = CheckGameModuleName(Name); !Problem.IsEmpty())
        {
            return Fail(OutError, Problem);
        }
        // Relativa si se puede (misma unidad): así la carpeta entera se puede mover o clonar en otro sitio.
        std::error_code Problem;
        std::filesystem::path Root = std::filesystem::relative(EngineRoot, Folder, Problem);
        if (Problem || Root.empty())
        {
            Root = EngineRoot;
        }
        std::wstring RootText = Root.make_preferred().wstring();
        if (!RootText.ends_with(L'\\'))
        {
            RootText += L'\\';
        }
        const std::string Guid = FGuid::NewGuid().ToString().ToUpper().ToStdString();
        const std::string NameText = Name.ToStdString();

        struct FFile
        {
            std::filesystem::path Path;
            const char* Template;
            bool bSourceCode; // con BOM, como el código del motor
        };
        const std::filesystem::path Source = Folder / L"Source";
        const FFile Files[] = {
            {Folder / (Name.ToWide() + L".vcxproj"), ProjectTemplate, false},
            {Folder / (Name.ToWide() + L".sln"), SolutionTemplate, true},
            {Source / (Name.ToWide() + L"Module.cpp"), ModuleTemplate, true},
            {Source / L"FaroGiratorio.h", HeaderTemplate, true},
            {Source / L"FaroGiratorio.cpp", SourceTemplate, true},
        };
        for (const FFile& File : Files)
        {
            if (std::filesystem::exists(File.Path, Problem))
            {
                return Fail(OutError, FormatText(FARO_TEXT("Scripting", "YaExiste", "Ya existe {}; no se ha creado nada."),
                                                 FString::FromWide(File.Path.wstring())));
            }
        }
        std::filesystem::create_directories(Source, Problem);
        for (const FFile& File : Files)
        {
            std::string Text = Fill(File.Template, "@NOMBRE@", NameText);
            Text = Fill(std::move(Text), "@GUID@", Guid);
            // En XML, & es especial: una carpeta puede llevarlo.
            Text = Fill(std::move(Text), "@MOTOR@", Fill(FString::FromWide(RootText).ToStdString(), "&", "&amp;"));
            Text = Fill(std::move(Text), "\n", "\r\n");
            std::ofstream Stream(File.Path, std::ios::binary);
            Stream << (File.bSourceCode ? "\xEF\xBB\xBF" : "") << Text;
            Stream.close();
            if (!Stream)
            {
                return Fail(OutError, FormatText(FARO_TEXT("Scripting", "NoEscribe", "No se ha podido escribir {}."), FString::FromWide(File.Path.wstring())));
            }
        }
        return true;
    }

    std::filesystem::path FindGameProject(const std::filesystem::path& Folder)
    {
        std::vector<std::filesystem::path> Projects;
        std::error_code Problem;
        for (const std::filesystem::directory_entry& Entry : std::filesystem::directory_iterator(Folder, Problem))
        {
            if (Entry.path().extension() == L".vcxproj")
            {
                Projects.push_back(Entry.path());
            }
        }
        return Projects.empty() ? std::filesystem::path() : *std::min_element(Projects.begin(), Projects.end());
    }
}
