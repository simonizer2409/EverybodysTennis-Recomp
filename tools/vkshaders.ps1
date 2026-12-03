# Compiles the Vulkan shaders into runtime\vk\shaders.h (needs the Android NDK's glslc)
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path -Parent $PSScriptRoot)
$glslc = (Get-ChildItem "$env:LOCALAPPDATA\Android\Sdk\ndk\*\shader-tools\windows-x86_64\glslc.exe" | Select-Object -Last 1).FullName
$out = "// made by tools\vkshaders.ps1 from runtime\vk\*.vert, *.frag`n"
foreach ($s in @('main.vert', ''), @('main.frag', ''), @('main.frag', 'DUAL'), @('quad.vert', ''), @('quad.frag', ''), @('down.frag', ''), @('up.frag', ''), @('fxaa.frag', ''), @('up2.frag', ''), @('bright.frag', ''), @('blur.frag', ''), @('enc.frag', '')) {
    $n = $s[0].Replace('.', '_') + $(if ($s[1]) { '_dual' } else { '' })
    $a = @('-O', '--target-env=vulkan1.0', '-mfmt=num', '-o', "$env:TEMP\spv.txt", "runtime\vk\$($s[0])")
    if ($s[1]) { $a = @("-D$($s[1])") + $a }
    & $glslc @a
    if ($LASTEXITCODE) { throw $s[0] }
    $out += "static const uint32_t spv_$n[] = {" + ([IO.File]::ReadAllText("$env:TEMP\spv.txt").Trim()) + "};`n"
}
[IO.File]::WriteAllText("$pwd\runtime\vk\shaders.h", $out)
