# Builds the GitHub release: dist\EverybodysTennisRecomp-Setup-<version>.exe and dist\SHA256SUMS.txt.
#
# The setup contains NO game code or data. It carries:
#   sdk\       the prebuilt runtime (libtennisrt.a, our own code) and the two headers the generated code includes
#   tools\     recomp.py (MIPS -> C) and chd.py (CHD -> ISO); tools\ps2: Jun's data from the user's own PS2 disc (optional)
#   toolchain\ the parts of llvm-mingw needed to compile the generated C and link the program
#   python\    the parts of CPython needed to run these tools
#   android\   base.apk (launcher, runtime, FFmpeg, libktx; no game code) and the parts of the Android NDK to compile and link
#   licenses\  license texts put next to the finished Android app
#   game\      files installed next to the program: FFmpeg DLLs (LGPL), ktx.dll, README, licenses
# The user's own disc image is decrypted, translated and compiled on their PC by the setup.
#
# Needs: a finished dev build (tools\build.ps1: generated\, build\ and game\EBOOT.elf) and the llvm-mingw
# toolchain on PATH (the same one CMake uses; it also contains CPython 3.12 under python\). For Android: JDK 17,
# Android SDK + NDK and a finished android\native\build.ps1. For texture packs: KTX-Software (ktx.dll), installed;
# its Android library is part of android\native\build.ps1.
param([string]$Version = "0.8.2", [string]$Toolchain = "")
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
if (-not $Toolchain) { $Toolchain = Split-Path -Parent (Split-Path -Parent (Get-Command clang).Source) }
$tc = (Resolve-Path $Toolchain).Path
$clang = Join-Path $tc 'bin\clang.exe'
$rel = Join-Path $root 'build\release'
$stage = Join-Path $rel 'stage'
$dist = Join-Path $root 'dist'
$ndk = (Get-ChildItem "$env:LOCALAPPDATA\Android\Sdk\ndk" -Directory | Sort-Object Name | Select-Object -Last 1).FullName
$llvm = "$ndk\toolchains\llvm\prebuilt\windows-x86_64"
Write-Host "toolchain: $tc"

function Invoke-Native([string]$exe, [string[]]$a) {
    & $exe @a
    if ($LASTEXITCODE -ne 0) { throw "$exe failed ($LASTEXITCODE)" }
}
function Copy-Into([string]$src, [string]$dst) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
    Copy-Item $src $dst -Force
}

if (Test-Path $rel) { Remove-Item -Recurse -Force $rel }
New-Item -ItemType Directory -Force $stage, "$rel\obj", $dist | Out-Null
foreach ($need in 'generated\funcs.h', 'game\EBOOT.elf') { if (-not (Test-Path $need)) { throw "$need missing - run tools\build.ps1 first" } }

# ---------------------------------------------------------------- 1. runtime library
Write-Host "== runtime"
$ffinc = (Get-ChildItem tools\ffmpeg -Directory -Filter 'ffmpeg-*' | Select-Object -First 1).FullName + '\include'
$cflags = @('-O2', '-std=c11', '-fno-strict-aliasing', '-D_CRT_SECURE_NO_WARNINGS', '-D_USE_MATH_DEFINES', '-DWIN32_LEAN_AND_MEAN',
    '-Wno-unused-label', '-Wno-unused-variable', '-Wno-unreachable-code', '-Wno-parentheses-equality', '-Wno-tautological-compare',
    '-Wno-unused-but-set-variable')
$jobs = foreach ($c in Get-ChildItem runtime -Filter *.c) {
    $o = "$rel\obj\$($c.BaseName).o"
    Start-Job -ScriptBlock { param($clang, $f, $o, $fl, $inc) & $clang -c @fl "-Iruntime" "-Iruntime\vk\include" "-I$inc" $f -o $o 2>&1; $LASTEXITCODE } `
        -ArgumentList $clang, $c.FullName, $o, $cflags, $ffinc -InitializationScript ([scriptblock]::Create("Set-Location '$root'"))
}
$jobs | Wait-Job | Out-Null
foreach ($j in $jobs) { $out = Receive-Job $j; if ($out[-1] -ne 0) { $out; throw "runtime compile failed" } }
New-Item -ItemType Directory -Force "$stage\sdk\lib", "$stage\sdk\include" | Out-Null
Invoke-Native (Join-Path $tc 'bin\llvm-ar.exe') (@('rcs', "$stage\sdk\lib\libtennisrt.a") + (Get-ChildItem "$rel\obj\*.o").FullName)
Copy-Item runtime\cpu.h, runtime\hle.h "$stage\sdk\include\"

# ---------------------------------------------------------------- 2. which toolchain files are needed
Write-Host "== toolchain subset"
$libs = @('user32', 'gdi32', 'winmm', 'msimg32', 'dxguid', 'setupapi', 'hid', 'bcrypt', 'gdiplus', 'comdlg32') | ForEach-Object { "-l$_" }
$genobj = foreach ($c in Get-ChildItem generated -Filter *.c) { "build\CMakeFiles\tennis.dir\generated\$($c.Name).obj" }
$ErrorActionPreference = 'Continue'  # the verbose link writes to stderr (an error in Windows PowerShell 5.1)
$link = & $clang -mwindows -o "$rel\linktest.exe" @genobj "$stage\sdk\lib\libtennisrt.a" @libs '-Wl,--stack,16777216' '-Wl,--verbose' 2>&1 |
    ForEach-Object { "$_" }
$ErrorActionPreference = 'Stop'
if ($LASTEXITCODE -ne 0) { $link | Select-Object -Last 20; throw "test link failed" }
$tcfwd = $tc.Replace('\', '/')
$used = @{}
foreach ($l in $link) {
    if ("$l" -match 'Reading (.+\.(a|o|lib))$') {
        $p = $Matches[1].Replace('\', '/')
        if ($p.StartsWith($tcfwd, [StringComparison]::OrdinalIgnoreCase)) { $used[$p.Substring($tcfwd.Length + 1)] = 1 }
    }
}
# headers of the generated code (via the compiler's dependency output)
$deps = & $clang -M -Iruntime -Igenerated '-D_USE_MATH_DEFINES' '-D_CRT_SECURE_NO_WARNINGS' '-DWIN32_LEAN_AND_MEAN' (Get-ChildItem generated -Filter *.c).FullName
foreach ($l in $deps) {
    foreach ($tok in ("$l" -replace '\\$', '') -split '\s+') {
        $p = $tok.Replace('\', '/')
        if ($p.StartsWith($tcfwd, [StringComparison]::OrdinalIgnoreCase)) { $used[$p.Substring($tcfwd.Length + 1)] = 1 }
    }
}
$tcfiles = @('bin/clang-22.exe', 'bin/ld.lld.exe', 'bin/libclang-cpp.dll', 'bin/libLLVM-22.dll', 'bin/libc++.dll', 'bin/libunwind.dll',
    'bin/x86_64-w64-windows-gnu.cfg', 'bin/mingw32-common.cfg') + $used.Keys
foreach ($f in $tcfiles | Sort-Object -Unique) {
    $dst = "$stage\toolchain\" + $f.Replace('/', '\')
    if ($f -eq 'bin/clang-22.exe') { $dst = "$stage\toolchain\bin\clang.exe" }
    Copy-Into (Join-Path $tc $f) $dst
}
Write-Host ("   {0} toolchain files" -f ($tcfiles | Sort-Object -Unique).Count)

# ---------------------------------------------------------------- 2b. the Android app without game code
Write-Host "== base app"
& powershell -ExecutionPolicy Bypass -File android\app-project\bauen.ps1 -Basis | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'app build failed' }
Copy-Into android\app-project\TennisRecomp-Basis.apk "$stage\android\base.apk"
Add-Type -AssemblyName System.IO.Compression.FileSystem
$z = [IO.Compression.ZipFile]::OpenRead("$stage\android\base.apk")
$bad = $z.Entries | Where-Object { $_.FullName -match 'libgame\.so|image\.bin|\.iso$' -or ($_.FullName -like 'lib/*' -and $_.FullName -notlike 'lib/arm64-v8a/*') }
New-Item -ItemType Directory -Force "$stage\android\lib" | Out-Null
[IO.Compression.ZipFileExtensions]::ExtractToFile($z.GetEntry('lib/arm64-v8a/libtennis.so'), "$stage\android\lib\libtennis.so", $true)
$z.Dispose()
if ($bad) { throw "base.apk must not contain $($bad.FullName -join ', ')" }

Write-Host "== NDK subset"
$sys = "$llvm\sysroot"
foreach ($f in 'crtbegin_so.o', 'crtend_so.o', 'libc.so', 'libm.so', 'libdl.so') { Copy-Into "$sys\usr\lib\aarch64-linux-android\29\$f" "$stage\android\lib\$f" }
Copy-Into (Get-ChildItem "$llvm\lib\clang\*\lib\linux\libclang_rt.builtins-aarch64-android.a").FullName "$stage\android\lib\libclang_rt.builtins-aarch64-android.a"
$deps = & $clang -M --target=aarch64-linux-android29 "--sysroot=$sys" -std=gnu11 -w -Iruntime -Igenerated (Get-ChildItem generated -Filter *.c).FullName
if ($LASTEXITCODE -ne 0) { throw 'dependency scan failed' }
$tcfwd = $tc.Replace('\', '/') + '/'; $sysfwd = $sys.Replace('\', '/') + '/'
$used = @{}
foreach ($l in $deps) {
    foreach ($tok in ("$l" -replace '\\$', '') -split '\s+') {
        if (-not $tok -or $tok.EndsWith(':')) { continue }
        $p = [IO.Path]::GetFullPath($tok).Replace('\', '/')
        if ($p.StartsWith($tcfwd, 'OrdinalIgnoreCase')) { $used["toolchain/" + $p.Substring($tcfwd.Length)] = $p }
        elseif ($p.StartsWith($sysfwd, 'OrdinalIgnoreCase')) { $used["android/sysroot/" + $p.Substring($sysfwd.Length)] = $p }
    }
}
foreach ($k in $used.Keys) { Copy-Into $used[$k] "$stage\$($k.Replace('/', '\'))" }
Write-Host "   $($used.Count) headers"

# ---------------------------------------------------------------- 3. Python subset
Write-Host "== python subset"
$pyhome = Join-Path $tc 'python'
$py = Join-Path $pyhome 'python.exe'
# what jun_setup.py imports (not dis.py: it would stand in for Python's own)
$ps2tools = 'jun_setup', 'jun_build', 'jun_voice', 'jun_pics', 'jun_export', 'ps2iso', 'xbx', 'xb', 'mdl2obj', 'ani2', 'ps2rig', 'racket', 'motionmap', 'facemorph', 'mor', 'tm2', 'vif', 'ps2c_render'
$probe = @"
import runpy, sys
sys.argv = ['recomp.py', r'$root\game\EBOOT.elf', '-', r'$rel\gen_probe']
try:
    runpy.run_path(r'$root\tools\recomp.py', run_name='__main__')
except SystemExit:
    pass
sys.path.insert(0, r'$root\tools')
import chd
sys.argv = ['apk.py', r'$stage\android\base.apk', r'$rel\probe.apk', r'$rel\probe-key.txt']
import apk
sys.path.insert(0, r'$root\tools\ps2')
import $($ps2tools -join ', ')
for m in list(sys.modules.values()):
    f = getattr(m, '__file__', None)
    if f: print('MOD', f)
"@
[IO.File]::WriteAllText("$rel\probe.py", $probe)
$mods = & $py -I -B "$rel\probe.py" | Where-Object { $_ -like 'MOD *' } | ForEach-Object { $_.Substring(4) }
foreach ($f in 'python.exe', 'python312.dll', 'python3.dll', 'vcruntime140.dll', 'vcruntime140_1.dll', 'LICENSE.txt', 'Lib\os.py') {
    Copy-Into (Join-Path $pyhome $f) "$stage\python\$f"
}
Copy-Item -Recurse (Join-Path $pyhome 'Lib\encodings') "$stage\python\Lib\encodings"
foreach ($m in $mods) {
    if (-not $m.StartsWith($pyhome, [StringComparison]::OrdinalIgnoreCase)) { continue }
    Copy-Into $m ("$stage\python\" + $m.Substring($pyhome.Length + 1))
}
Get-ChildItem "$stage\python" -Recurse -Directory -Filter __pycache__ | Remove-Item -Recurse -Force
New-Item -ItemType Directory -Force "$stage\tools" | Out-Null
Copy-Item tools\recomp.py, tools\chd.py, tools\apk.py, tools\iso.py "$stage\tools\"
New-Item -ItemType Directory -Force "$stage\tools\ps2" | Out-Null
foreach ($m in $ps2tools) { Copy-Item "tools\ps2\$m.py" "$stage\tools\ps2\" }

# ---------------------------------------------------------------- 4. files installed with the game
Write-Host "== game files"
$ff = (Get-ChildItem tools\ffmpeg -Directory -Filter 'ffmpeg-*' | Select-Object -First 1).FullName
New-Item -ItemType Directory -Force "$stage\game\licenses" | Out-Null
foreach ($d in 'avcodec-62.dll', 'avutil-60.dll', 'swresample-6.dll') { Copy-Item "$ff\bin\$d" "$stage\game\" }
$ktx = "$env:ProgramFiles\KTX-Software"  # texture packs (runtime\texpack.inc)
if (-not (Test-Path "$ktx\bin\ktx.dll")) { throw 'KTX-Software is not installed (ktx.dll)' }
Copy-Item "$ktx\bin\ktx.dll" "$stage\game\"
Copy-Item "$ktx\share\doc\KTX-Software\html\license.html" "$stage\game\licenses\KTX-Software.html"
Copy-Item README.md, README.de.md, THIRD-PARTY-NOTICES.md "$stage\game\"
Copy-Item LICENSE "$stage\game\LICENSE.txt"
Copy-Item "$ff\LICENSE.txt" "$stage\game\licenses\FFmpeg-LGPL.txt"
Copy-Item (Join-Path $tc 'LICENSE.TXT') "$stage\game\licenses\LLVM-and-llvm-mingw.txt"
Copy-Item (Join-Path $pyhome 'LICENSE.txt') "$stage\game\licenses\Python.txt"

New-Item -ItemType Directory -Force "$stage\licenses" | Out-Null
Copy-Item "$stage\game\LICENSE.txt", THIRD-PARTY-NOTICES.md, "$stage\game\licenses\*" "$stage\licenses\"
Copy-Item "$ndk\NOTICE" "$stage\licenses\Android-NDK.txt"

# ---------------------------------------------------------------- 5. self-test of the stage
Write-Host "== self-test: staged python + compiler"
& "$stage\python\python.exe" -I -B "$stage\tools\recomp.py" game\EBOOT.elf - "$rel\gen" | Out-Null
if ($LASTEXITCODE -ne 0) { throw "staged python failed" }
foreach ($f in Get-ChildItem generated -File | Where-Object Name -ne 'stubs.c') {  # stubs.c: log names differ without nids.json
    if ((Get-FileHash $f.FullName).Hash -ne (Get-FileHash "$rel\gen\$($f.Name)").Hash) { throw "staged recomp output differs: $($f.Name)" }
}
& "$stage\toolchain\bin\clang.exe" -c -O2 -std=c11 -fno-strict-aliasing -w "-I$stage\sdk\include" "-I$rel\gen" "$rel\gen\stubs.c" -o "$rel\stubs_test.o"
if ($LASTEXITCODE -ne 0) { throw "staged compiler failed" }
& "$stage\toolchain\bin\clang.exe" -mwindows -o "$rel\linktest2.exe" @genobj "$stage\sdk\lib\libtennisrt.a" @libs '-Wl,--stack,16777216'
if ($LASTEXITCODE -ne 0) { throw "staged linker failed" }

# ---------------------------------------------------------------- 6. setup program and packing
Write-Host "== setup"
[IO.File]::WriteAllText("$rel\version.h", "#define VERSION_STR `"$Version`"`n")
Invoke-Native (Join-Path $tc 'bin\x86_64-w64-mingw32-windres.exe') @('-I', 'installer', '-I', $rel, '-O', 'coff', '-i', 'installer\setup.rc', '-o', "$rel\setup.res")
$sflags = @('-O2', '-municode', '-mwindows', '-D_WIN32_WINNT=0x0A00', "-I$rel")  # version from $rel\version.h
Invoke-Native $clang ($sflags + @('-o', "$rel\setup_stub.exe", 'installer\setup.c', 'installer\disc.c', 'installer\payload.c', "$rel\setup.res",
    '-lbcrypt', '-lcomctl32', '-lole32', '-luuid', '-lshell32', '-lcomdlg32', '-ladvapi32', '-lcabinet'))
Invoke-Native $clang @('-O2', '-municode', '-D_WIN32_WINNT=0x0A00', '-o', "$rel\pack.exe", 'installer\pack.c', '-lcabinet')
# the self-test must not leave compiled Python files behind (they hold the local folder path)
Get-ChildItem "$stage" -Recurse -Directory -Filter __pycache__ | Remove-Item -Recurse -Force
# no local folder names or signing keys in what is published
[IO.Compression.ZipFile]::ExtractToDirectory("$stage\android\base.apk", "$rel\apk_check")
foreach ($f in Get-ChildItem $stage, "$rel\apk_check" -Recurse -File) {
    if ($f.Name -match 'key\.txt|\.jks$') { throw "key file in the stage: $($f.FullName)" }
    $t = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($f.FullName))
    if ($t.IndexOf($env:USERNAME + '\', [StringComparison]::OrdinalIgnoreCase) -ge 0 -or $t.IndexOf('Users/' + $env:USERNAME, [StringComparison]::OrdinalIgnoreCase) -ge 0) { throw "local path in $($f.FullName)" }
}
$out = Join-Path $dist "EverybodysTennisRecomp-Setup-$Version.exe"
Invoke-Native "$rel\pack.exe" @($stage, "$rel\setup_stub.exe", $out)
$h = (Get-FileHash $out -Algorithm SHA256).Hash.ToLower()
[IO.File]::WriteAllText((Join-Path $dist 'SHA256SUMS.txt'), "$h  $(Split-Path -Leaf $out)`n")
Write-Host ("OK: {0} ({1:N1} MB)" -f $out, ((Get-Item $out).Length / 1MB))
