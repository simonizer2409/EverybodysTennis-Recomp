# Compiles the Vulkan shaders into runtime\vk\shaders.h (needs the Android NDK's glslc)
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path -Parent $PSScriptRoot)
$glslc = (Get-ChildItem "$env:LOCALAPPDATA\Android\Sdk\ndk\*\shader-tools\windows-x86_64\glslc.exe" | Select-Object -Last 1).FullName
$out = "// made by tools\vkshaders.ps1 from runtime\vk\*.vert, *.frag`n"
foreach ($s in @('main.vert', ''), @('main.frag', ''), @('main.frag', 'DUAL'), @('quad.vert', ''), @('quad.frag', ''), @('down.frag', ''), @('up.frag', ''), @('fxaa.frag', ''), @('up2.frag', ''), @('bright.frag', ''), @('blur.frag', ''), @('enc.frag', ''), @('rm.vert', ''), @('rm.frag', ''), @('rm.frag', 'DUAL'), @('rm_shadow.vert', ''), @('rm_shadow.frag', ''), @('rm_pre.frag', ''), @('rm_full.vert', ''), @('rm_ao.frag', ''), @('rm_blur.frag', ''), @('rm_mat.frag', ''), @('rm_plant.vert', ''), @('rm_plant.vert', 'SHADOW'), @('rm.frag', 'PLANT'), @('rm_plant.vert', 'FLOOR'), @('rm.frag', 'FLOOR'), @('rm.frag', 'CLOTH'), @('rm_mirror.vert', ''), @('rm_plant.vert', 'MIRROR'), @('rm_mirror.frag', ''), @('rm_mirror.frag', 'SKY'), @('rm_ss.frag', ''), @('rm_ss.frag', 'GEO')) {
    $n = $s[0].Replace('.', '_') + $(if ($s[1]) { '_' + $s[1].ToLower().Replace(' ', '_') } else { '' })
    $a = @('-O', '--target-env=vulkan1.0', '-mfmt=num', '-o', "$env:TEMP\spv.txt", "runtime\vk\$($s[0])")
    if ($s[1]) { $a = @($s[1].Split(' ') | ForEach-Object { "-D$_" }) + $a }
    & $glslc @a
    if ($LASTEXITCODE) { throw $s[0] }
    $out += "static const uint32_t spv_$n[] = {" + ([IO.File]::ReadAllText("$env:TEMP\spv.txt").Trim()) + "};`n"
}
[IO.File]::WriteAllText("$pwd\runtime\vk\shaders.h", $out)
