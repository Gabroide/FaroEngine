# auditar_uia.ps1 — recorre el árbol UIA del editor o del Runtime en marcha y señala los fallos que un lector notaría:
# elementos con foco sin nombre, sin tipo o sin sitio en la pantalla, y hermanos que suenan igual (etapa 15B).
#
# No sustituye a FastPass de Accessibility Insights (no mira contraste ni tabulación): lo adelanta, y se puede repetir.
# Usa la API nativa de UIA, la de los lectores: la de .NET no reconoce los controles comunes de Windows.
# Trabaja con una copia del programa en una carpeta temporal, con su propia carpeta Saved: no toca las preferencias
# ni los proyectos recientes de quien lo usa. Mientras dura (unos segundos) no hay que tocar la ventana que se abre.
#
# Uso: powershell -File tools\auditar_uia.ps1 [-Programa Editor|Runtime] [-Config Development] [-Detalle]
# Código de salida: 0 = sin fallos; 1 = con fallos; 2 = no se ha podido comprobar.
param([ValidateSet('Editor', 'Runtime')][string]$Programa = 'Editor', [string]$Config = 'Development', [switch]$Detalle)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$Root = Split-Path -Parent $PSScriptRoot
$Work = Join-Path ([IO.Path]::GetTempPath()) ('FaroAuditoria_' + [guid]::NewGuid().ToString('N'))
$Process = $null
$Audit = $null
try
{
New-Item -ItemType Directory -Force "$Work\bin", "$Work\Prueba\Content\Niveles" | Out-Null

# Los tipos COM de UIA salen de la propia biblioteca de Windows: no hace falta instalar nada.
Add-Type @'
using System;
using System.Reflection;
using System.Reflection.Emit;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
public class FaroTypeLib : ITypeLibImporterNotifySink
{
    [DllImport("oleaut32.dll", CharSet = CharSet.Unicode, PreserveSig = false)]
    static extern void LoadTypeLibEx(string File, int Kind, out ITypeLib Lib);
    public void ReportEvent(ImporterEventKind Kind, int Code, string Message) {}
    public Assembly ResolveRef(object Lib) { return null; }
    public static void Convert(string Folder)
    {
        ITypeLib Lib;
        LoadTypeLibEx("UIAutomationCore.dll", 2, out Lib);
        string Old = Environment.CurrentDirectory;
        Environment.CurrentDirectory = Folder;
        try
        {
            AssemblyBuilder Built = new TypeLibConverter().ConvertTypeLibToAssembly(Lib, "Interop.UIA.dll", TypeLibImporterFlags.None, new FaroTypeLib(), null, null, "UIA", null);
            Built.Save("Interop.UIA.dll");
        }
        finally { Environment.CurrentDirectory = Old; }
    }
}
'@
[FaroTypeLib]::Convert($Work)
# Con /link los tipos quedan dentro y la biblioteca no se carga: así la carpeta se puede borrar al terminar.
$Compiler = New-Object System.CodeDom.Compiler.CompilerParameters
$Compiler.CompilerOptions = "/link:`"$Work\Interop.UIA.dll`""
$Compiler.GenerateInMemory = $true
$Compiler.ReferencedAssemblies.AddRange(@('System.dll', 'System.Core.dll', 'Microsoft.CSharp.dll'))
Add-Type -CompilerParameters $Compiler @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using UIA;
public class FaroAudit
{
    const int Name = 30005, Type = 30003, LocalType = 30004, Focusable = 30009, Offscreen = 30022, Rect = 30001, Class = 30012, SelectionItem = 10010;
    const int TabItem = 50019, TitleBar = 50037, ListItem = 50007, TreeItem = 50024, DataItem = 50029;
    readonly CUIAutomation Api = new CUIAutomation();
    readonly IUIAutomationCacheRequest Cache;
    IUIAutomationElement Window;
    public readonly SortedSet<string> Problems = new SortedSet<string>();
    public readonly List<string> Lines = new List<string>();
    public int Focusables;

    public FaroAudit(IntPtr Handle)
    {
        Window = Api.ElementFromHandle(Handle);
        Cache = Api.CreateCacheRequest();
        Cache.TreeScope = TreeScope.TreeScope_Subtree;
        Cache.TreeFilter = Api.ControlViewCondition;
        foreach (int Property in new[] {Name, Type, LocalType, Focusable, Offscreen, Rect, Class}) Cache.AddProperty(Property);
    }
    [DllImport("user32.dll")] static extern IntPtr GetMenu(IntPtr Window);
    [DllImport("user32.dll")] static extern int GetMenuItemCount(IntPtr Menu);
    [DllImport("user32.dll")] static extern uint GetMenuItemID(IntPtr Menu, int Index);
    [DllImport("user32.dll")] static extern IntPtr GetSubMenu(IntPtr Menu, int Index);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetMenuStringW(IntPtr Menu, uint Item, StringBuilder Text, int Size, uint Flags);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr Window, uint Message, IntPtr WParam, IntPtr LParam);
    [DllImport("user32.dll")] static extern uint GetMenuState(IntPtr Menu, uint Item, uint Flags);
    [DllImport("user32.dll")] static extern IntPtr SendMessageTimeoutW(IntPtr Window, uint Message, IntPtr WParam, IntPtr LParam, uint Flags, uint Milliseconds, out IntPtr Result);
    [DllImport("user32.dll")] static extern bool IsWindowEnabled(IntPtr Window);
    [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr Window, uint Command);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr Window, StringBuilder Text, int Size);

    // Las órdenes que abren un diálogo son las que acaban en puntos suspensivos.
    static void FindCommands(IntPtr Main, IntPtr Menu, string Ending, List<KeyValuePair<string, uint>> Result, SortedSet<string> Disabled)
    {
        IntPtr Ignored;
        SendMessageTimeoutW(Main, 0x117, Menu, IntPtr.Zero, 2, 2000, out Ignored); // WM_INITMENUPOPUP: así el menú dice qué se puede ahora
        for (int Index = 0; Index < GetMenuItemCount(Menu); ++Index)
        {
            IntPtr Sub = GetSubMenu(Menu, Index);
            if (Sub != IntPtr.Zero) { FindCommands(Main, Sub, Ending, Result, Disabled); continue; }
            StringBuilder Text = new StringBuilder(256);
            GetMenuStringW(Menu, (uint)Index, Text, 256, 0x400);
            string Label = Text.ToString().Split('\t')[0].Replace("&", "");
            if (Label == "" || !Label.EndsWith(Ending)) continue;
            if ((GetMenuState(Menu, (uint)Index, 0x400) & 3) != 0) Disabled.Add(Label);
            else Result.Add(new KeyValuePair<string, uint>(Label, GetMenuItemID(Menu, Index)));
        }
    }
    static bool WaitEnabled(IntPtr Window, bool bEnabled, int Milliseconds)
    {
        for (int Wait = 0; Wait < Milliseconds && IsWindowEnabled(Window) != bEnabled; Wait += 50) System.Threading.Thread.Sleep(50);
        return IsWindowEnabled(Window) == bEnabled;
    }
    readonly HashSet<string> Done = new HashSet<string>();
    public readonly SortedSet<string> Foreign = new SortedSet<string>(); // los diálogos de Windows (elegir un archivo) no se revisan
    public readonly SortedSet<string> Closed = new SortedSet<string>();  // los que no se han abierto con lo que hay en este proyecto

    // Lanza una orden del menú por su nombre, sin abrir nada: para preparar lo que hace falta.
    public bool Run(IntPtr Main, string Label)
    {
        List<KeyValuePair<string, uint>> Commands = new List<KeyValuePair<string, uint>>();
        FindCommands(Main, GetMenu(Main), "", Commands, new SortedSet<string>());
        foreach (KeyValuePair<string, uint> Command in Commands)
            if (Command.Key == Label) return PostMessageW(Main, 0x111, (IntPtr)(long)Command.Value, IntPtr.Zero);
        return false;
    }
    // Abre cada diálogo que se pueda ahora, lo recorre y lo cierra sin aceptar.
    public bool ScanDialogs(IntPtr Main, List<string> Opened)
    {
        List<KeyValuePair<string, uint>> Commands = new List<KeyValuePair<string, uint>>();
        FindCommands(Main, GetMenu(Main), "...", Commands, Closed);
        IUIAutomationElement Editor = Window;
        foreach (KeyValuePair<string, uint> Command in Commands)
        {
            if (Done.Contains(Command.Key)) continue;
            PostMessageW(Main, 0x111, (IntPtr)(long)Command.Value, IntPtr.Zero);
            if (!WaitEnabled(Main, false, 1500)) { Closed.Add(Command.Key); continue; }
            System.Threading.Thread.Sleep(300);
            IntPtr Dialog = GetWindow(Main, 6); // GW_ENABLEDPOPUP
            StringBuilder Kind = new StringBuilder(128);
            GetClassNameW(Dialog, Kind, 128);
            if (Dialog != Main && Kind.ToString().StartsWith("Faro"))
            {
                Window = Api.ElementFromHandle(Dialog);
                Scan();
                Window = Editor;
                Opened.Add(Command.Key);
            }
            else Foreign.Add(Command.Key);
            Done.Add(Command.Key);
            Closed.Remove(Command.Key);
            PostMessageW(Dialog, 0x10, IntPtr.Zero, IntPtr.Zero);
            if (!WaitEnabled(Main, true, 3000)) { Problems.Add("No se cierra el diálogo «" + Command.Key + "»: el recorrido acaba ahí."); return false; }
        }
        Closed.ExceptWith(Done);
        return true;
    }
    public string Title { get { return Window.CurrentName; } }
    public void Scan() { Visit(Window.BuildUpdatedCache(Cache), "", 0); }

    static string Describe(IUIAutomationElement Element)
    {
        string Text = Element.CachedName ?? "";
        return Element.CachedLocalizedControlType + " «" + (Text.Length > 60 ? Text.Substring(0, 60) + "…" : Text).Replace("\r", " ").Replace("\n", " ") + "»";
    }
    void Visit(IUIAutomationElement Element, string Path, int Depth)
    {
        string Here = Path + (Path == "" ? "" : " > ") + Describe(Element);
        bool bFocusable = Element.CachedIsKeyboardFocusable != 0;
        Lines.Add(new string(' ', Depth * 2) + Describe(Element) + (bFocusable ? " (foco)" : ""));
        if (bFocusable)
        {
            ++Focusables;
            string Tail = " [" + Element.CachedClassName + "]";
            // La barra de título la pone Windows, sin nombre en ningún programa: el título está en la ventana.
            if (string.IsNullOrWhiteSpace(Element.CachedName) && Element.CachedControlType != TitleBar) Problems.Add("Sin nombre: " + Here + Tail);
            if (string.IsNullOrWhiteSpace(Element.CachedLocalizedControlType)) Problems.Add("Sin tipo: " + Here + Tail);
            tagRECT Box = Element.CachedBoundingRectangle;
            if (Element.CachedIsOffscreen == 0 && (Box.right <= Box.left || Box.bottom <= Box.top)) Problems.Add("Sin sitio en la pantalla: " + Here + Tail);
        }
        IUIAutomationElementArray Children = Element.GetCachedChildren();
        HashSet<string> Names = new HashSet<string>();
        for (int Index = 0; Children != null && Index < Children.Length; ++Index)
        {
            IUIAutomationElement Child = Children.GetElement(Index);
            int Kind = Child.CachedControlType;
            // Las filas de una lista o un árbol, y las celdas de una fila, pueden repetirse: se distinguen por su posición.
            if (Child.CachedIsKeyboardFocusable != 0 && Child.CachedIsOffscreen == 0 && Element.CachedControlType != ListItem && Kind != ListItem && Kind != TreeItem && Kind != DataItem &&
                !Names.Add(Child.CachedLocalizedControlType + "|" + Child.CachedName))
                Problems.Add("Dos hermanos iguales: " + Here + " > " + Describe(Child));
            Visit(Child, Here, Depth + 1);
        }
    }
    public List<string> GetTabs()
    {
        List<string> Result = new List<string>();
        IUIAutomationElementArray Found = Window.FindAll(TreeScope.TreeScope_Descendants, Api.CreatePropertyCondition(Type, TabItem));
        for (int Index = 0; Index < Found.Length; ++Index) Result.Add(Found.GetElement(Index).CurrentName);
        return Result;
    }
    public bool SelectTab(string Tab)
    {
        IUIAutomationElement Found = Window.FindFirst(TreeScope.TreeScope_Descendants, Api.CreateAndCondition(Api.CreatePropertyCondition(Type, TabItem), Api.CreatePropertyCondition(Name, Tab)));
        if (Found == null) return false;
        ((IUIAutomationSelectionItemPattern)Found.GetCurrentPattern(SelectionItem)).Select();
        return true;
    }
}
'@

    Copy-Item "$Root\Binaries\x64\$Config\$Programa.exe" "$Work\bin"
    Copy-Item "$Root\Content" "$Work\Content" -Recurse
    $Project = "$Work\Prueba\Prueba.faroproject"
    [IO.File]::WriteAllText($Project, '{"Version":1,"Name":"Prueba"}')
    $Options = @{ FilePath = "$Work\bin\$Programa.exe"; PassThru = $true }
    if ($Programa -eq 'Editor') { $Options.ArgumentList = "`"$Project`"" }
    $Process = Start-Process @Options
    for ($Wait = 0; $Wait -lt 60 -and $Process.MainWindowHandle -eq 0; $Wait++) { Start-Sleep -Milliseconds 250; $Process.Refresh() }
    if ($Process.HasExited -or $Process.MainWindowHandle -eq 0) { Write-Output 'No se ha abierto ninguna ventana.'; exit 2 }
    Start-Sleep -Seconds 2
    $Audit = New-Object FaroAudit $Process.MainWindowHandle
    Write-Output "Ventana: $($Audit.Title)"
    $Audit.Scan()
    # Cada panel está en una pestaña: se eligen todas, una detrás de otra.
    $Tabs = $Audit.GetTabs()
    foreach ($Tab in $Tabs)
    {
        if ($Audit.SelectTab($Tab)) { Start-Sleep -Milliseconds 500; $Audit.Scan() } else { [void]$Audit.Problems.Add("La pestaña «$Tab» ha desaparecido al recorrerlas.") }
    }
    if ($Programa -eq 'Editor' -and $Tabs.Count -eq 0) { Write-Output 'No se ha visto ninguna pestaña: el recorrido no vale.'; exit 2 }
    Write-Output "Pestañas recorridas: $($Tabs.Count). $($Tabs -join ', ')"
    if ($Programa -eq 'Editor')
    {
        # Casi todas las órdenes dependen del panel activo y de que haya algo elegido.
        [void]$Audit.Run($Process.MainWindowHandle, 'Crear actor con malla')
        Start-Sleep -Milliseconds 500
        $Dialogs = New-Object 'System.Collections.Generic.List[string]'
        foreach ($Tab in 'Viewport', 'World Outliner', 'Content Browser', 'Grafo', 'Interfaz', 'Animación', 'Efectos', 'Secuenciador')
        {
            [void]$Audit.SelectTab($Tab)
            Start-Sleep -Milliseconds 300
            if (-not $Audit.ScanDialogs($Process.MainWindowHandle, $Dialogs)) { break }
        }
        Write-Output "Diálogos recorridos: $($Dialogs.Count). $($Dialogs -join ', ')"
        Write-Output "De Windows, sin revisar: $($Audit.Foreign -join ', ')"
        Write-Output "No se abren con lo que hay en el proyecto de prueba: $($Audit.Closed -join ', ')"
    }
}
finally
{
    if ($Process -and -not $Process.HasExited)
    {
        [void]$Process.CloseMainWindow()
        if (-not $Process.WaitForExit(5000)) { $Process.Kill(); $Process.WaitForExit() }
    }
    Remove-Item $Work -Recurse -Force -ErrorAction SilentlyContinue # solo la carpeta creada arriba
}
if ($Detalle) { $Audit.Lines | ForEach-Object { Write-Output $_ } }
Write-Output "Elementos: $($Audit.Lines.Count), con foco: $($Audit.Focusables). Fallos: $($Audit.Problems.Count)."
$Audit.Problems | ForEach-Object { Write-Output $_ }
exit [int]($Audit.Problems.Count -gt 0)
