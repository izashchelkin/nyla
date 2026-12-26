#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/../.."
out=${2:-firmware-stm32h523-hub75-life/build}
case "${1:-release}" in
    debug|Debug) profile=debug ;;
    release|Release) profile=release ;;
    *) exit 2 ;;
esac
mkdir -p "$out"
if [[ $profile == debug ]]; then flags=(-O2 -g); else flags=(-O2 -DNDEBUG); fi
clang++ -x c++ -std=c++23 --target=thumbv8m.main-none-eabi -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -ffreestanding -nostdlib -nostdinc++ -fuse-ld=lld -DDEVICE_PROFILE_STM32H523=1 -DMEMPAGE_SIZE=4096 -Werror=double-promotion -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-strict-aliasing -fno-unwind-tables -fno-asynchronous-unwind-tables -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla "${flags[@]}" -I. -Wl,-T,commons/device_profile/device_profile_stm32h523.ld firmware-stm32h523-hub75-life/life.cc -o "$out/life.elf"
