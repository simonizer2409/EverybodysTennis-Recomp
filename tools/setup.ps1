# One-time developer preparation from your own disc image (.iso or .chd), then a first build:
#   powershell -ExecutionPolicy Bypass -File tools\setup.ps1 -Image "D:\Games\Everybodys Tennis.iso"
# Writes game\disc.iso (CHD unpacked, ISO hard-linked or copied) and game\EBOOT.elf (decrypted program).
# Players do not need this: they use the setup from the release (installer\setup.c).
param([Parameter(Mandatory = $true)][string]$Image)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
New-Item -ItemType Directory -Force game, analysis, build | Out-Null
$Image = (Resolve-Path $Image).Path

if (-not (Test-Path game\disc.iso)) {
    if ($Image -like '*.chd') {
        Write-Host "Unpacking the CHD to game\disc.iso ..."
        python -I tools\chd.py $Image iso game\disc.iso
        if ($LASTEXITCODE -ne 0) { throw "CHD unpacking failed" }
    } else {
        try { New-Item -ItemType HardLink -Path game\disc.iso -Target $Image | Out-Null }
        catch { Copy-Item $Image game\disc.iso }
    }
}
if (-not (Test-Path game\EBOOT.elf)) {
    Write-Host "Decrypting the program ..."
    clang -O2 -municode -o build\disctest.exe installer\disctest.c installer\disc.c -lbcrypt
    if ($LASTEXITCODE -ne 0) { throw "could not build installer\disctest.c" }
    & build\disctest.exe (Resolve-Path game\disc.iso).Path (Join-Path $root 'game\EBOOT.elf')
    if ($LASTEXITCODE -ne 0) { throw "decryption failed - is this the European disc (UCES01420)?" }
}
# optional: names of the PSP system functions for the log, read from a local PPSSPP installation
$ppsspp = 'C:\Program Files\PPSSPP\PPSSPPWindows64.exe'
if (-not (Test-Path analysis\nids.json) -and (Test-Path $ppsspp)) { python -I tools\nid_from_ppsspp.py $ppsspp analysis\nids.json }
& (Join-Path $PSScriptRoot 'build.ps1')
