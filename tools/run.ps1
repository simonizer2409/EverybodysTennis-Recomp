# Runs bin\tennis.exe for N seconds (the game exits itself via --exit-after).
# Extra game arguments as one string, e.g. -GameArgs "--shots 120 --trace-hle"
param([int]$Seconds = 15, [string]$GameArgs = "")
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'bin\tennis.exe'
$extra = @($GameArgs -split '[ ,]+' | Where-Object { $_ })
$args2 = @('--exit-after', "$Seconds") + $extra
$p = Start-Process $exe -ArgumentList $args2 -PassThru -WorkingDirectory (Join-Path $root 'bin')
if (-not $p.WaitForExit(($Seconds + 20) * 1000)) {
    "game did not exit by itself (scheduler stuck?) - killing"
    $p.Kill()
    [void]$p.WaitForExit(10000)
}
"exit code: $($p.ExitCode)"
