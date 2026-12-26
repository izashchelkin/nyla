#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/../.."
out=${2:-nyla-wm/build}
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
"$dxc" "${spirv[@]}" "${debug[@]}" -T vs_6_0 -E main -Fo "$shaders/ui.vs.hlsl.spv" commons/ui/shaders/ui.vs.hlsl
od -An -v -tx1 "$shaders/ui.vs.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/ui.vs.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/ui.ps.hlsl.spv" commons/ui/shaders/ui.ps.hlsl
od -An -v -tx1 "$shaders/ui.ps.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/ui.ps.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T vs_6_0 -E main -Fo "$shaders/window.vs.hlsl.spv" nyla-wm/shaders/window.vs.hlsl
od -An -v -tx1 "$shaders/window.vs.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/window.vs.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/window.ps.hlsl.spv" nyla-wm/shaders/window.ps.hlsl
od -An -v -tx1 "$shaders/window.ps.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/window.ps.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T vs_6_0 -E main -Fo "$shaders/system_load.vs.hlsl.spv" nyla-wm/shaders/system_load.vs.hlsl
od -An -v -tx1 "$shaders/system_load.vs.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/system_load.vs.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/system_load.ps.hlsl.spv" nyla-wm/shaders/system_load.ps.hlsl
od -An -v -tx1 "$shaders/system_load.ps.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/system_load.ps.hlsl.spv.inc"

"$compiler" -x c++ -std=c++23 "${flags[@]}" -nostdinc++ -fno-exceptions -fno-rtti \
    -fno-threadsafe-statics -fno-strict-aliasing -fvisibility=hidden -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -I. -DNYLA_HEADLESS -DRHI_NAMES=1 -I"$shaders" \
    nyla-wm/unity.cc -o "$out/bin/nyla-wm" -nostdlib++ -lm -pthread -ldl -linput -lxkbcommon -lgbm
