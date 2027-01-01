# Baut die App nach <Projekt>\TennisRecomp.apk (signiert, verkleinert)
#   powershell -ExecutionPolicy Bypass -File bauen.ps1
# Voraussetzungen (scripts\einrichten.ps1 des Skills): Microsoft OpenJDK 17, Android-SDK unter %LOCALAPPDATA%\Android\Sdk
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$jdk = Get-ChildItem 'C:\Program Files\Microsoft' -Directory -Filter 'jdk-17*' -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $jdk) { throw 'JDK 17 fehlt (winget install Microsoft.OpenJDK.17)' }
$env:JAVA_HOME = $jdk.FullName
$env:ANDROID_HOME = Join-Path $env:LOCALAPPDATA 'Android\Sdk'
$env:Path = "$env:JAVA_HOME\bin;$env:Path"
"sdk.dir=" + ($env:ANDROID_HOME -replace '\\', '\\') | Set-Content (Join-Path $here 'local.properties') -Encoding ascii
# Signaturschluessel einmalig anlegen (gehoert zum Projekt, nicht loeschen)
$ks = Join-Path $here 'app.jks'
if (-not (Test-Path $ks)) {
    & keytool -genkeypair -keystore $ks -storepass tennisrecomp -keypass tennisrecomp -alias tennisrecomp -keyalg RSA -keysize 2048 -validity 20000 -dname 'CN=TennisRecomp' | Out-Null
}
# Lizenztexte fuer die Seite "Lizenzen" in der App
$lic = Join-Path $here 'app\src\main\assets\licenses'
$repo = Split-Path -Parent (Split-Path -Parent $here)
New-Item -ItemType Directory -Force $lic | Out-Null
Copy-Item (Join-Path $repo 'android\licenses\*'), (Join-Path $repo 'THIRD-PARTY-NOTICES.md') $lic -Force
Copy-Item (Join-Path $repo 'LICENSE') (Join-Path $lic 'LICENSE.txt') -Force
Push-Location $here
try {
    # --no-daemon: sonst haelt der Gradle-Daemon die Konsole offen und der Aufruf "endet" nie
    & .\gradlew.bat assembleRelease --no-daemon --project-cache-dir "$env:LOCALAPPDATA\TennisRecompAndroidBuild\gradle-cache" --console=plain -q
    if ($LASTEXITCODE -ne 0) { throw "Bauen fehlgeschlagen ($LASTEXITCODE)" }
} finally { Pop-Location }
$name = 'TennisRecomp.apk'
$apk = Join-Path $env:LOCALAPPDATA 'TennisRecompAndroidBuild\app\outputs\apk\release\app-release.apk'
Copy-Item $apk (Join-Path $here $name) -Force
Write-Host "Fertig: $(Join-Path $here $name)"
