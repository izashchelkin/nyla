#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/../.."
options=()
while [[ ${1:-} == --* ]]; do
    options+=("$1")
    shift
done
out=${2:-nyla-term/build}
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
core=0
headless=0
for option in "${options[@]}" "${@:4}"; do
    case "$option" in
        --core-only) core=1 ;;
        --headless) headless=1 ;;
        --sanitize)
            [[ $profile == debug ]] || exit 2
            flags+=(-fsanitize=undefined -fsanitize-trap=undefined) ;;
        *) exit 2 ;;
    esac
done

"$compiler" -x c++ -std=c++23 "${flags[@]}" -nostdinc++ -fno-exceptions -fno-rtti \
    -fno-threadsafe-statics -fno-strict-aliasing -fvisibility=hidden -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -I. -DNYLA_HEADLESS -DBUILD_BACKEND \
    nyla-term/unity.cc -o "$out/bin/nyla-term-backend" -nostdlib++ -lm -pthread -ldl -lutil
if (( core )); then exit 0; fi

spirv=(-spirv -DSPIRV=1 -fspv-target-env=vulkan1.3 -fvk-use-dx-layout -fspv-reflect)
"$dxc" "${spirv[@]}" "${debug[@]}" -T vs_6_0 -E main -Fo "$shaders/cell.vs.hlsl.spv" nyla-term/frontend/shaders/cell.vs.hlsl
od -An -v -tx1 "$shaders/cell.vs.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/cell.vs.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/cell.ps.hlsl.spv" nyla-term/frontend/shaders/cell.ps.hlsl
od -An -v -tx1 "$shaders/cell.ps.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/cell.ps.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/cell_lcd.ps.hlsl.spv" nyla-term/frontend/shaders/cell_lcd.ps.hlsl
od -An -v -tx1 "$shaders/cell_lcd.ps.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/cell_lcd.ps.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T vs_6_0 -E main -Fo "$shaders/scrollbar.vs.hlsl.spv" nyla-term/frontend/shaders/scrollbar.vs.hlsl
od -An -v -tx1 "$shaders/scrollbar.vs.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/scrollbar.vs.hlsl.spv.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/scrollbar.ps.hlsl.spv" nyla-term/frontend/shaders/scrollbar.ps.hlsl
od -An -v -tx1 "$shaders/scrollbar.ps.hlsl.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/scrollbar.ps.hlsl.spv.inc"
desktop=()
if (( headless )); then
    flags+=(-DNYLA_HEADLESS)
else
    desktop=(-lxkbcommon)
fi

"$compiler" -x c++ -std=c++23 "${flags[@]}" -nostdinc++ -fno-exceptions -fno-rtti \
    -fno-threadsafe-statics -fno-strict-aliasing -fvisibility=hidden -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -I. -DRHI_NAMES=1 -I"$shaders" \
    nyla-term/unity.cc -o "$out/bin/nyla-term" -nostdlib++ -lm -pthread -ldl "${desktop[@]}" -lutil
