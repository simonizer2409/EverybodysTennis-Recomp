# Regenerates C from the decrypted EBOOT, builds bin\tennis.exe and prepares bin\data.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

python -I tools\recomp.py game\EBOOT.elf analysis\nids.json generated  # nids.json is optional (log names only)
if ($LASTEXITCODE -ne 0) { throw "recompiler failed" }

# a previous test run may still hold bin\tennis.exe open: move it aside (renaming works while locked)
if (Test-Path bin\tennis.exe) {
    New-Item -ItemType Directory -Force bin\old | Out-Null
    Move-Item bin\tennis.exe ("bin\old\tennis_" + [DateTime]::Now.Ticks + ".exe")
}
# always reconfigure so new runtime source files are picked up by the glob
if (-not (Test-Path build\build.ninja)) { cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang | Out-Null }
else { cmake -S . -B build | Out-Null }
cmake --build build
if ($LASTEXITCODE -ne 0) { throw "build failed" }

New-Item -ItemType Directory -Force bin\data | Out-Null
# FFmpeg runtime DLLs for ATRAC3/ATRAC3plus (LGPL build, see tools\ffmpeg)
$ff = Get-ChildItem tools\ffmpeg -Directory -Filter 'ffmpeg-*' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($ff) { foreach ($d in 'avcodec-*.dll', 'avutil-*.dll', 'swresample-*.dll') { Copy-Item (Join-Path $ff.FullName "bin\$d") bin\ -Force } }
Copy-Item generated\image.bin bin\data\ -Force
if (-not (Test-Path bin\data\disc.iso)) {
    if (-not (Test-Path game\disc.iso)) { throw "game\disc.iso missing - run tools\setup.ps1" }
    New-Item -ItemType HardLink -Path bin\data\disc.iso -Target (Resolve-Path game\disc.iso) | Out-Null
}
Write-Host "OK: bin\tennis.exe"
