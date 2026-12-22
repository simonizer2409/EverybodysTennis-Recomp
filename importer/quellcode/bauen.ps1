# Baut die EXE aus App.cs (nur .NET Framework 4.x noetig, ist in Windows enthalten).
# Aufruf (im Projektordner):  powershell -ExecutionPolicy Bypass -File quellcode\bauen.ps1
# Erwartete Struktur:  <Projekt>\quellcode\App.cs, \quellcode\bauen.ps1, \quellcode\lib\*.dll, <Projekt>\App.ico (optional)
param([string]$Name = 'MeineApp')   # Name der EXE; gleich wie App.Name in App.cs
$ErrorActionPreference = 'Stop'
$src  = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent $src
$lib  = Join-Path $src 'lib'
$fw   = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
$csc  = Join-Path $fw 'csc.exe'
$out  = Join-Path $root "$Name.exe"
$ico  = Get-ChildItem $root -Filter *.ico -File | Select-Object -First 1

$cargs = @('/nologo', '/target:winexe', '/platform:x64', '/optimize+', '/nowarn:4014', "/out:$out",
  "/r:$(Join-Path $lib 'Microsoft.Web.WebView2.Core.dll')",
  "/r:$(Join-Path $lib 'Microsoft.Web.WebView2.WinForms.dll')",
  "/r:$(Join-Path $fw 'System.Net.Http.dll')",
  '/r:System.Windows.Forms.dll', '/r:System.Drawing.dll', '/r:System.Core.dll',
  "/resource:$(Join-Path $lib 'Microsoft.Web.WebView2.Core.dll'),Microsoft.Web.WebView2.Core.dll",
  "/resource:$(Join-Path $lib 'Microsoft.Web.WebView2.WinForms.dll'),Microsoft.Web.WebView2.WinForms.dll",
  "/resource:$(Join-Path $lib 'WebView2Loader.dll'),WebView2Loader.dll")
if ($ico) { $cargs += "/win32icon:$($ico.FullName)" }
$cargs += (Join-Path $src 'App.cs')

& $csc @cargs
if ($LASTEXITCODE -ne 0) { throw "Kompilieren fehlgeschlagen ($LASTEXITCODE)" }
Write-Host "Fertig: $out"
