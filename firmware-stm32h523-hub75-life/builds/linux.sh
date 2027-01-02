#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/../.."
profile=${1:-release}
out=${2:-firmware-stm32h523-hub75-life/build}
case $profile in
    release) mode=-DNDEBUG ;;
    debug) mode=-g ;;
    *) exit 2 ;;
esac
mkdir -p "$out"

clang++ -O2 $mode -std=c++23 --target=thumbv8m.main-none-eabi -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -ffreestanding -nostdlib -nostdinc++ -fuse-ld=lld -Werror=double-promotion -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -fno-unwind-tables -fno-asynchronous-unwind-tables \
    -DDEVICE_PROFILE_STM32H523=1 -DMEMPAGE_SIZE=4096 -I. -Wl,-T,commons/device_profile/device_profile_stm32h523.ld \
    "${@:3}" firmware-stm32h523-hub75-life/life.cc -o "$out/life.elf"
