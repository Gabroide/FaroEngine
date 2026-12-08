@echo off
rem Compila FaroEngine.sln y muestra SOLO errores (ahorra tokens). Uso: tools\build.cmd [Debug|Development|Release] [Proyecto]
setlocal
set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Development"
set "TARGET="
if not "%~2"=="" set "TARGET=/t:%~2"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do set "MSBUILD=%%i"
if not defined MSBUILD (echo No se encuentra MSBuild. Instala Visual Studio 2022 con C++. & exit /b 2)
"%MSBUILD%" "%~dp0..\FaroEngine.sln" %TARGET% /m /nologo /v:quiet /clp:ErrorsOnly;NoSummary /p:Configuration=%CONFIG% /p:Platform=x64
if errorlevel 1 (echo COMPILACION FALLIDA [%CONFIG%] & exit /b 1)
echo COMPILACION OK [%CONFIG%]
