<#
  exportar_simbolos.ps1 — escribe el archivo .def con la API del motor que exporta un ejecutable (11A).

  Por qué: el motor son bibliotecas estáticas y el juego, una DLL. Si la DLL enlazara esas mismas
  bibliotecas tendría su propia copia del registro de clases, de los nombres y del recolector de
  basura, y no se entendería con el editor. En su lugar, el editor exporta las funciones del motor
  (un .exe puede hacerlo, igual que una DLL) y el juego enlaza contra Editor.lib.

  Se generan solas en vez de marcar cada clase con una macro: así cualquier función pública nueva
  del motor está disponible para el juego sin acordarse de nada.

  Lo llama MSBuild (tools\FaroExports.targets) antes de enlazar. Uso manual:
    exportar_simbolos.ps1 -Def salida.def -Libs "Core.lib;Engine.lib"
#>
param([Parameter(Mandatory)][string]$Def, [Parameter(Mandatory)][string]$Libs)
$ErrorActionPreference = 'Stop'

# Funciones cuyo ámbito es el espacio de nombres Faro, sin plantillas (esas las compila quien las usa):
# ?Función@Clase@Faro@@..., o ??0Clase@Faro@@... para constructores y operadores. Tras @@ va una letra;
# un dígito sería una variable. ??_ son tablas y funciones que genera el propio compilador.
$Function = [regex]'^\?(\?[0-9A-Z])?\w*(@\w+)*@Faro@@[A-Z]'
$Private = [regex]'\?A0x|@Editor@Faro@@'
# Las únicas variables que se comparten: las categorías del registro (LogObject...).
$Category = [regex]'^\?\w+@@3VFLogCategory@Faro@@A$'

$Symbols = New-Object 'System.Collections.Generic.SortedSet[string]' ([StringComparer]::Ordinal)
foreach ($Lib in $Libs.Split(';', [StringSplitOptions]::RemoveEmptyEntries)) {
    $Lines = & dumpbin.exe /nologo /linkermember:1 $Lib
    if ($LASTEXITCODE -ne 0) { Write-Output "exportar_simbolos.ps1 : error FARO1: dumpbin no ha podido leer $Lib"; exit 1 }
    foreach ($Line in $Lines) {
        # "    1A2B4 ?Nombre@Faro@@..."
        $Name = $Line.Substring($Line.LastIndexOf(' ') + 1)
        if (-not $Name.StartsWith('?')) { continue }
        if ($Function.IsMatch($Name) -and -not $Private.IsMatch($Name)) { [void]$Symbols.Add($Name) }
        elseif ($Category.IsMatch($Name)) { [void]$Symbols.Add("$Name DATA") }
    }
}
# El formato PE numera las funciones exportadas con 16 bits.
if ($Symbols.Count -eq 0 -or $Symbols.Count -gt 65000) {
    Write-Output "exportar_simbolos.ps1 : error FARO2: $($Symbols.Count) símbolos exportados; tienen que ser entre 1 y 65000."
    exit 1
}
$Text = New-Object System.Text.StringBuilder
[void]$Text.AppendLine('EXPORTS')
foreach ($Symbol in $Symbols) { [void]$Text.Append('  ').AppendLine($Symbol) }
[IO.File]::WriteAllText($Def, $Text.ToString())
