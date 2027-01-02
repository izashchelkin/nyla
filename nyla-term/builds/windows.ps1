#requires -Version 7.4
param(
    [ValidateSet("Debug", "Release")]
    [string]$Profile = "Release",
    [string]$BuildRoot = "",
    [switch]$Headless,
    [string[]]$Flags = @()
)

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$out = if ($BuildRoot) { [IO.Path]::GetFullPath($BuildRoot) } else { "$root/nyla-term/build" }
$packages = "$env:SystemDrive/pkg"
New-Item -ItemType Directory -Force "$out/bin", "$out/obj" | Out-Null

if ($Profile -eq "Debug") {
    $mode = -split "/Ob0 /Od /MDd /RTC1 /Zi /FS /DRHI_VALIDATIONS=1"
    $dxcMode = "-Zi", "-Qembed_debug", "-Od"
} else {
    $mode = -split "/O2 /MD /DNDEBUG /DRHI_VALIDATIONS=0"
    $dxcMode = @()
}
$suffix = if ($Headless) { "-headless" } else { "" }
if ($Headless) { $mode += "/DNYLA_HEADLESS" }

$shaders = "$out/shaders/$($Profile.ToLowerInvariant())"
New-Item -ItemType Directory -Force $shaders | Out-Null
$dxc = "$packages/directx-shader-compiler/bin/x64/dxc.exe"
if (-not (Test-Path -LiteralPath $dxc)) { $dxc = "dxc.exe" }
foreach ($shader in @(
    "nyla-term/frontend/shaders/cell.vs.hlsl"
    "nyla-term/frontend/shaders/scrollbar.vs.hlsl"
    "nyla-term/frontend/shaders/scrollbar.ps.hlsl"
    "commons/cells/shaders/cell.ps.hlsl"
    "commons/cells/shaders/cell_lcd.ps.hlsl"
)) {
    $name = Split-Path -Leaf $shader
    $file = "$shaders/$name.dxil"
    & $dxc @dxcMode -T "$($name.Split(".")[1])_6_0" -E main -Fo $file "$root/$shader"
    $bytes = [Convert]::ToHexString([IO.File]::ReadAllBytes($file)) -replace "..", "0x$&," -replace ".{160}", "$&`n"
    [IO.File]::WriteAllText("$file.inc", $bytes)
}

[IO.File]::WriteAllText("$out/obj/icon.rc", "1 ICON `"$($root.Replace("\", "/"))/nyla-term/icon/nyla-term.ico`"`n")
rc /nologo /fo "$out/obj/icon.res" "$out/obj/icon.rc"

cl /nologo /TP /std:c++latest /Zc:preprocessor /EHs- /EHc- /GR- /Zc:threadSafeInit- /utf-8 /arch:AVX2 @mode `
    /DMEMPAGE_SIZE=4096 /DRHI_NAMES=1 /DNYLA_HEADLESS /DBUILD_BACKEND "/I$root" "/I$shaders" @Flags "$root/nyla-term/unity.cc" `
    "/Fe:$out/bin/nyla-term-backend.exe" "/Fo:$out/obj/nyla-term-backend.obj" "/Fd:$out/obj/nyla-term-backend.pdb" `
    /link user32.lib shell32.lib bcrypt.lib uuid.lib gdi32.lib advapi32.lib d3d12.lib dxgi.lib dxguid.lib

cl /nologo /TP /std:c++latest /Zc:preprocessor /EHs- /EHc- /GR- /Zc:threadSafeInit- /utf-8 /arch:AVX2 @mode `
    /DMEMPAGE_SIZE=4096 /DRHI_NAMES=1 "/I$root" "/I$shaders" @Flags "$root/nyla-term/unity.cc" `
    "/Fe:$out/bin/nyla-term$suffix.exe" "/Fo:$out/obj/nyla-term$suffix.obj" "/Fd:$out/obj/nyla-term$suffix.pdb" `
    /link user32.lib shell32.lib bcrypt.lib uuid.lib gdi32.lib advapi32.lib d3d12.lib dxgi.lib dxguid.lib "$out/obj/icon.res"

Copy-Item "$packages/conpty/runtimes/win-x64/native/conpty.dll" "$out/bin/"
Copy-Item "$packages/conpty/build/native/runtimes/x64/OpenConsole.exe" "$out/bin/"
