@echo off
rem Ejecuta las pruebas mostrando solo fallos y el resumen. Uso: tools\test.cmd [Config] [filtro]
setlocal
set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Development"
"%~dp0..\Binaries\x64\%CONFIG%\Tests.exe" --quiet %2
