# Converts bin\shots\*.bmp to PNG in the given folder (for viewing) and clears the BMPs.
param([Parameter(Mandatory = $true)][string]$Out)
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
New-Item -ItemType Directory -Force $Out | Out-Null
Get-ChildItem (Join-Path $root 'bin\shots') -Filter *.bmp | ForEach-Object {
    $b = [System.Drawing.Bitmap]::FromFile($_.FullName)
    $b.Save((Join-Path $Out ($_.BaseName + '.png')), [System.Drawing.Imaging.ImageFormat]::Png)
    $b.Dispose()
    Remove-Item $_.FullName
    $_.BaseName
}
