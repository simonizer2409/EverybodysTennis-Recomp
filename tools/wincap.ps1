# Captures the game window (also Direct3D content) after the given delays, for checking test runs.
param([Parameter(Mandatory = $true)][int[]]$At, [Parameter(Mandatory = $true)][string]$Out)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class WinCap {
    [DllImport("user32.dll")] public static extern IntPtr FindWindow(string cls, string title);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
New-Item -ItemType Directory -Force $Out | Out-Null
$t0 = Get-Date
foreach ($s in $At) {
    while (((Get-Date) - $t0).TotalSeconds -lt $s) { Start-Sleep -Milliseconds 200 }
    $h = [IntPtr]::Zero
    foreach ($p in Get-Process tennis -ErrorAction SilentlyContinue) { if ($p.MainWindowTitle -like "*Recomp*") { $h = $p.MainWindowHandle } }
    if ($h -eq [IntPtr]::Zero) { continue }
    $r = New-Object WinCap+RECT
    [void][WinCap]::GetClientRect($h, [ref]$r)
    $bmp = New-Object System.Drawing.Bitmap ([Math]::Max(1, $r.R)), ([Math]::Max(1, $r.B))
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $dc = $g.GetHdc()
    [void][WinCap]::PrintWindow($h, $dc, 3)  # client area, full content
    $g.ReleaseHdc($dc)
    $bmp.Save((Join-Path $Out ("win_{0:D3}.png" -f $s)), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
}
