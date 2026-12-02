# Draws the setup's icon (a tennis ball, no game artwork) into installer\setup.ico (PNG entries 16-256 px).
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$sizes = 16, 24, 32, 48, 64, 256
$pngs = foreach ($s in $sizes) {
    $bmp = New-Object System.Drawing.Bitmap $s, $s
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.Clear([System.Drawing.Color]::Transparent)
    $m = [Math]::Max(1, $s / 16)
    $rect = New-Object System.Drawing.RectangleF $m, $m, ($s - 2 * $m), ($s - 2 * $m)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddEllipse($rect)
    $br = New-Object System.Drawing.Drawing2D.PathGradientBrush $path
    $br.CenterPoint = New-Object System.Drawing.PointF ($s * 0.38), ($s * 0.35)
    $br.CenterColor = [System.Drawing.Color]::FromArgb(255, 232, 255, 120)
    $br.SurroundColors = @([System.Drawing.Color]::FromArgb(255, 150, 200, 20))
    $g.FillEllipse($br, $rect)
    # the two curved seams
    $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(245, 255, 255, 255)), ([Math]::Max(1.0, $s / 14.0))
    $g.SetClip($path)
    $g.DrawArc($pen, -$s * 0.55, $s * 0.08, $s * 0.95, $s * 0.84, -50, 100)
    $g.DrawArc($pen, $s * 0.60, $s * 0.08, $s * 0.95, $s * 0.84, 130, 100)
    $g.ResetClip()
    $g.Dispose()
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    , $ms.ToArray()
}
$out = New-Object System.IO.MemoryStream
$w = New-Object System.IO.BinaryWriter $out
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $s = $sizes[$i]; $len = $pngs[$i].Length
    $w.Write([byte]($s % 256)); $w.Write([byte]($s % 256)); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$len); $w.Write([uint32]$offset)
    $offset += $len
}
foreach ($p in $pngs) { $w.Write($p) }
$w.Flush()
[IO.File]::WriteAllBytes((Join-Path $root 'installer\setup.ico'), $out.ToArray())
"installer\setup.ico written"
