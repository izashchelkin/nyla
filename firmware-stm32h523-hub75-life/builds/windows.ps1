#requires -Version 7.0
param(
    [ValidateSet("Debug", "Release")]
    [string]$Profile = "Release",
    [string]$BuildRoot = ""
)

$ErrorActionPreference = "Stop"
$project = Split-Path -Parent $PSScriptRoot
$root = Split-Path -Parent $project
$out = if ($BuildRoot) { [IO.Path]::GetFullPath($BuildRoot) } else { Join-Path $project "build" }
New-Item -ItemType Directory -Force $out | Out-Null
$flags = if ($Profile -eq "Debug") { @("-O2", "-g") } else { @("-O2", "-DNDEBUG") }
clang++ -x c++ -std=c++23 --target=thumbv8m.main-none-eabi -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -ffreestanding -nostdlib -nostdinc++ -fuse-ld=lld -DDEVICE_PROFILE_STM32H523=1 -DMEMPAGE_SIZE=4096 -Werror=double-promotion -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-strict-aliasing -fno-unwind-tables -fno-asynchronous-unwind-tables -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla @flags "-I$root" `
    "-Wl,-T,$root/commons/device_profile/device_profile_stm32h523.ld" "$project/life.cc" -o "$out/life.elf"
exit $LASTEXITCODE
