#requires -Version 7.0
param(
    [ValidateSet("Debug", "Release")]
    [string]$Profile = "Release",
    [string]$BuildRoot = "",
    [string]$PackageRoot = $(if ($IsWindows) { Join-Path ([IO.Path]::GetPathRoot([Environment]::SystemDirectory)) "pkg" } else { "/var/lib/nyla/windows" }),
    [switch]$Headless
)

$ErrorActionPreference = "Stop"
$project = Split-Path -Parent $PSScriptRoot
$root = Split-Path -Parent $project
$out = if ($BuildRoot) { [IO.Path]::GetFullPath($BuildRoot) } else { Join-Path $project "build" }
$dxc = Join-Path $PackageRoot "directx-shader-compiler/bin/x64/dxc.exe"
if (-not (Test-Path -LiteralPath $dxc)) { $dxc = "dxc.exe" }
if (-not $IsWindows) { $dxc = "dxc" }
$shaders = Join-Path $out "shaders/$($Profile.ToLowerInvariant())"
New-Item -ItemType Directory -Force "$out/bin", "$out/obj", $shaders | Out-Null

if ($Profile -eq "Debug") {
    $flags = if ($IsWindows) { @("/Ob0", "/Od", "/MDd", "/RTC1", "/Zi", "/FS", "/DRHI_VALIDATIONS=1") } else { @("-O0", "-g", "-DRHI_VALIDATIONS=1") }
    $debugFlags = @("-Zi", "-Qembed_debug", "-Od")
} else {
    $flags = if ($IsWindows) { @("/O2", "/MD", "/DNDEBUG", "/DRHI_VALIDATIONS=0") } else { @("-O2", "-DNDEBUG", "-DRHI_VALIDATIONS=0", "-fno-isolate-erroneous-paths-dereference") }
    $debugFlags = @()
}

function Build-Shader($Stage, $Source) {
    $output = Join-Path $shaders "$([IO.Path]::GetFileName($Source)).dxil"
    & $dxc @debugFlags -T $Stage -E main -Fo $output "$root/$Source"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    $bytes = [IO.File]::ReadAllBytes($output)
    $lines = for ($i = 0; $i -lt $bytes.Length; $i += 32) {
        $last = [Math]::Min($i + 31, $bytes.Length - 1)
        ($bytes[$i..$last] -join ", ") + ","
    }
    [IO.File]::WriteAllLines("$output.inc", [string[]]$lines)
}

Build-Shader vs_6_0 "emulator-hub75/shaders/panel.vs.hlsl"
Build-Shader ps_6_0 "emulator-hub75/shaders/panel.ps.hlsl"
$name = "emulator-hub75"
if ($Headless) {
    $flags += "-DNYLA_HEADLESS"
    $name += "-headless"
}

if ($IsWindows) {
    cl /nologo /TP /std:c++latest /Zc:preprocessor /EHs- /EHc- /GR- /Zc:threadSafeInit- /arch:AVX2 /utf-8 @flags `
        "-I$root" /DMEMPAGE_SIZE=4096 "-I$shaders" /DRHI_NAMES=1 "$root/emulator-hub75/unity.cc" `
        "/Fe:$out/bin/$name.exe" "/Fo:$out/obj/$name.obj" "/Fd:$out/obj/$name.pdb" `
        /link user32.lib shell32.lib xinput.lib bcrypt.lib ole32.lib uuid.lib gdi32.lib advapi32.lib d3d12.lib dxgi.lib dxguid.lib
} else {
    x86_64-w64-mingw32-g++ -x c++ -std=c++23 -static -nostdinc++ -nostdlib++ -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-strict-aliasing -mavx2 -mfma -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla @flags `
        "-I$root" -DMEMPAGE_SIZE=4096 "-I$shaders" -DRHI_NAMES=1 "$root/emulator-hub75/unity.cc" -o "$out/bin/$name.exe" `
        -luser32 -lshell32 -lxinput -lbcrypt -lole32 -luuid -lgdi32 -ladvapi32 -ld3d12 -ldxgi -ldxguid
}
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
exit 0
