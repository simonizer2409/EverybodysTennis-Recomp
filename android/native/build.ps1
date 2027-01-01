# Builds the native part for Android: libtennis.so, the runtime. It holds no game code: translate.c makes that on the
# phone, from the user's own disc, for arm64 only. Output: android\app-project\app\src\main\jniLibs\<abi>\
param([string[]]$Abi = @('arm64-v8a'))
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root
$ndk = Get-ChildItem "$env:LOCALAPPDATA\Android\Sdk\ndk" -Directory | Sort-Object Name | Select-Object -Last 1
$clang = "$($ndk.FullName)\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe"
$ff = (Get-ChildItem tools\ffmpeg -Directory -Filter 'ffmpeg-*' | Select-Object -First 1).FullName + '\include'
$target = @{ 'arm64-v8a' = 'aarch64-linux-android29' }
Add-Type -AssemblyName System.IO.Compression.FileSystem
function Invoke-Compile($files, $obj, $flags) {
    $todo = @($files | Where-Object { $o = "$obj\$($_.BaseName).o"; -not (Test-Path $o) -or (Get-Item $o).LastWriteTime -lt $_.LastWriteTime -or (Get-Item $o).LastWriteTime -lt $script:newest })
    $jobs = @()
    foreach ($f in $todo) {
        $o = "$obj\$($f.BaseName).o"
        $jobs += Start-Process $clang -ArgumentList ($flags + @('-c', "`"$($f.FullName)`"", '-o', "`"$o`"")) -NoNewWindow -PassThru -RedirectStandardError "$o.txt"
        while (@($jobs | Where-Object { -not $_.HasExited }).Count -ge [Environment]::ProcessorCount) { Start-Sleep -Milliseconds 100 }
    }
    $jobs | ForEach-Object { $_.WaitForExit() }
    foreach ($f in $todo) { $o = "$obj\$($f.BaseName).o"; $t = Get-Content "$o.txt" -Raw; if ($t -match 'error:') { $t; throw "$($f.Name) failed" } }
    Write-Host "   $(@($todo).Count) files compiled"
}
foreach ($a in $Abi) {
    Write-Host "== $a"
    $obj = "build\android\$a"
    $lib = "android\app-project\app\src\main\jniLibs\$a"
    New-Item -ItemType Directory -Force "$obj\rt", $lib | Out-Null
    $base = @("--target=$($target[$a])", '-O2', '-std=gnu11', '-fno-strict-aliasing', '-fPIC', '-Wno-everything', '-ffunction-sections', '-fvisibility=default')
    $script:newest = (Get-ChildItem runtime\*.h, runtime\*.inc, android\native\compat\*.h, android\native\shaders\*.h -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1).LastWriteTime
    $rt = @(Get-ChildItem runtime\*.c | Where-Object Name -notin 'platform_win.c', 'pad.c', 'osk.c') + @(Get-Item android\native\compat\compat.c)
    Invoke-Compile $rt "$obj\rt" ($base + @('-DTENNIS_SPLIT', '-Iandroid\native\compat', '-Iandroid\native\shaders', '-Iruntime', "-I`"$ff`""))
    & $clang "--target=$($target[$a])" -shared -o "$lib\libtennis.so" (Get-ChildItem "$obj\rt\*.o").FullName -llog -landroid -lnativewindow -laaudio -lvulkan -lm -ldl '-Wl,-z,max-page-size=16384' '-Wl,-soname,libtennis.so' '-Wl,-Bsymbolic'
    if ($LASTEXITCODE) { throw 'link failed' }
    $z = [IO.Compression.ZipFile]::OpenRead((Get-ChildItem "download\ffmpeg-android\*-android-arm64.jar").FullName)
    foreach ($n in 'libavcodec.so', 'libavutil.so', 'libswresample.so') { $e = $z.GetEntry("lib/$a/$n"); [IO.Compression.ZipFileExtensions]::ExtractToFile($e, "$root\$lib\$n", $true) }
    $z.Dispose()
    # texture packs (runtime\texpack.inc): libktx.so of KTX-Software (KTX-Software-*-Android.zip, unpacked in download\ktx-android)
    $ktx = Get-Item "download\ktx-android\KTX-Software-*-Android\$a\lib\libktx.so"
    & "$(Split-Path $clang)\llvm-strip.exe" --strip-unneeded -o "$lib\libktx.so" $ktx.FullName
    if ($LASTEXITCODE) { throw 'libktx.so' }
    Get-ChildItem $lib | ForEach-Object { '{0,8:N1} MB {1}' -f ($_.Length / 1MB), $_.Name }
}
