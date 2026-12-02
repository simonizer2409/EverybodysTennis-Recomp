# Tiles PNG screenshots of a folder into one contact sheet (for checking test runs at a glance).
param([Parameter(Mandatory = $true)][string]$Dir, [Parameter(Mandatory = $true)][string]$Out,
      [string]$Filter = '*.png', [int]$Cols = 4, [int]$W = 360, [int]$Skip = 0, [int]$Take = 16)
Add-Type -AssemblyName System.Drawing
$files = Get-ChildItem $Dir -Filter $Filter | Sort-Object Name | Select-Object -Skip $Skip -First $Take
if (-not $files) { return }
$H = [int]($W * 272 / 480)
$rows = [math]::Ceiling($files.Count / $Cols)
$sheet = New-Object System.Drawing.Bitmap ($Cols * $W), ($rows * ($H + 16))
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.Clear([System.Drawing.Color]::Black)
$font = New-Object System.Drawing.Font 'Segoe UI', 9
$i = 0
foreach ($f in $files) {
    $img = [System.Drawing.Image]::FromFile($f.FullName)
    $x = ($i % $Cols) * $W; $y = [math]::Floor($i / $Cols) * ($H + 16)
    $g.DrawImage($img, $x, $y + 16, $W, $H)
    $g.DrawString($f.BaseName, $font, [System.Drawing.Brushes]::Yellow, $x + 2, $y)
    $img.Dispose(); $i++
}
$sheet.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $sheet.Dispose()
