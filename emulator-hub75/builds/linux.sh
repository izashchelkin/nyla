#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/../.."
name=emulator-hub75
headless=0
if [[ ${1:-} == --headless ]]; then
    headless=1
    name+=-headless
    shift
fi
out=${2:-emulator-hub75/build}
case "${1:-release}" in
    debug|Debug) profile=debug ;;
    release|Release) profile=release ;;
    *) exit 2 ;;
esac
shaders="$out/shaders/$profile"
mkdir -p "$out/bin" "$shaders"
debug=()
if [[ $profile == debug ]]; then
    flags=(-O0 -g -DRHI_VALIDATIONS=1)
    debug=(-Zi -Qembed_debug -Od)
else
    flags=(-O2 -DNDEBUG -DRHI_VALIDATIONS=0)
fi
compiler=clang++
if [[ $profile == release ]]; then
    compiler=g++
    flags+=(-fno-isolate-erroneous-paths-dereference)
fi
flags+=(-DMEMPAGE_SIZE=4096 -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-pie -no-pie)
if [[ $(uname -m) == x86_64 ]]; then flags+=(-mavx2 -mfma -fcf-protection=none); fi
dxc=${3:-dxc}

spirv=(-spirv -DSPIRV=1 -fspv-target-env=vulkan1.3 -fvk-use-dx-layout -fspv-reflect)
"$dxc" "${spirv[@]}" "${debug[@]}" -T vs_6_0 -E main -Fo "$shaders/panel.vs.hlsl.spv" emulator-hub75/shaders/panel.vs.hlsl
od -An -v -tx1 "$shaders/panel.vs.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/panel.vs.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/panel.ps.hlsl.spv" emulator-hub75/shaders/panel.ps.hlsl
od -An -v -tx1 "$shaders/panel.ps.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/panel.ps.hlsl.spv.inc"
desktop=()
if (( headless )); then
    flags+=(-DNYLA_HEADLESS)
else
    desktop=(-lxkbcommon)
fi

"$compiler" -x c++ -std=c++23 "${flags[@]}" -nostdinc++ -fno-exceptions -fno-rtti \
    -fno-threadsafe-statics -fno-strict-aliasing -fvisibility=hidden -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -I. -DRHI_NAMES=1 -I"$shaders" \
    emulator-hub75/unity.cc -o "$out/bin/$name" -nostdlib++ -lm -pthread -ldl "${desktop[@]}"
