#requires -Version 7.4
param(
    [ValidateSet("Debug", "Release")]
    [string]$Profile = "Release",
    [string]$BuildRoot = "",
    [string[]]$Flags = @()
)

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$out = if ($BuildRoot) { [IO.Path]::GetFullPath($BuildRoot) } else { "$root/firmware-stm32h523-hub75-life/build" }
New-Item -ItemType Directory -Force $out | Out-Null
$mode = if ($Profile -eq "Debug") { "-g" } else { "-DNDEBUG" }

clang++ -O2 $mode -std=c++23 --target=thumbv8m.main-none-eabi -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -ffreestanding -nostdlib -nostdinc++ -fuse-ld=lld -Werror=double-promotion -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -fno-unwind-tables -fno-asynchronous-unwind-tables `
    -DDEVICE_PROFILE_STM32H523=1 -DMEMPAGE_SIZE=4096 "-I$root" "-Wl,-T,$root/commons/device_profile/device_profile_stm32h523.ld" `
    @Flags "$root/firmware-stm32h523-hub75-life/life.cc" -o "$out/life.elf"
