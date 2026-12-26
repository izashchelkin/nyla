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
sdk=$(xcrun --sdk macosx --show-sdk-path)
flags+=(-isysroot "$sdk" -DMEMPAGE_SIZE="$(getconf PAGESIZE)" -fno-objc-exceptions)
if [[ $(uname -m) == x86_64 ]]; then flags+=(-mavx2 -mfma); fi
dxc=${3:-dxc}
core=0
headless=0
for option in "${options[@]}" "${@:5}"; do
    case "$option" in
        --core-only) core=1 ;;
        --headless) headless=1 ;;
        --sanitize)
            flags+=(-fsanitize=undefined -fsanitize-trap=undefined) ;;
        *) exit 2 ;;
    esac
done

"$compiler" -x objective-c++ -std=c++23 "${flags[@]}" -nostdinc++ -fno-exceptions -fno-rtti \
    -fno-threadsafe-statics -fno-strict-aliasing -fvisibility=hidden -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -I. -DNYLA_HEADLESS -DBUILD_BACKEND \
    nyla-term/unity.cc -o "$out/bin/nyla-term-backend" -nostdlib++
if (( core )); then exit 0; fi
cross=${4:-$(brew --prefix spirv-cross)}
clang++ -isysroot "$sdk" -std=c++23 -nostdinc++ -nostdlib++ -O2 -DNDEBUG -DNYLA_HEADLESS -I. -I"$cross/include/spirv_cross" tools/metal/spirv_to_metal.cc \
    -L"$cross/lib" -lspirv-cross-c-shared -Wl,-rpath,"$cross/lib" -o "$out/spirv_to_metal"

spirv=(-spirv -DSPIRV=1 -fspv-target-env=vulkan1.3 -fvk-use-dx-layout -fspv-reflect)
"$dxc" "${spirv[@]}" "${debug[@]}" -T vs_6_0 -E main -Fo "$shaders/cell.vs.hlsl.spv" nyla-term/frontend/shaders/cell.vs.hlsl
"$out/spirv_to_metal" "$shaders/cell.vs.hlsl.spv" "$shaders/cell.vs.hlsl.metal"
od -An -v -tx1 "$shaders/cell.vs.hlsl.metal" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/cell.vs.hlsl.metal.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/cell.ps.hlsl.spv" nyla-term/frontend/shaders/cell.ps.hlsl
"$out/spirv_to_metal" "$shaders/cell.ps.hlsl.spv" "$shaders/cell.ps.hlsl.metal"
od -An -v -tx1 "$shaders/cell.ps.hlsl.metal" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/cell.ps.hlsl.metal.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/cell_lcd.ps.hlsl.spv" nyla-term/frontend/shaders/cell_lcd.ps.hlsl
"$out/spirv_to_metal" "$shaders/cell_lcd.ps.hlsl.spv" "$shaders/cell_lcd.ps.hlsl.metal"
od -An -v -tx1 "$shaders/cell_lcd.ps.hlsl.metal" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/cell_lcd.ps.hlsl.metal.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T vs_6_0 -E main -Fo "$shaders/scrollbar.vs.hlsl.spv" nyla-term/frontend/shaders/scrollbar.vs.hlsl
"$out/spirv_to_metal" "$shaders/scrollbar.vs.hlsl.spv" "$shaders/scrollbar.vs.hlsl.metal"
od -An -v -tx1 "$shaders/scrollbar.vs.hlsl.metal" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/scrollbar.vs.hlsl.metal.inc"
"$dxc" "${spirv[@]}" "${debug[@]}" -T ps_6_0 -E main -Fo "$shaders/scrollbar.ps.hlsl.spv" nyla-term/frontend/shaders/scrollbar.ps.hlsl
"$out/spirv_to_metal" "$shaders/scrollbar.ps.hlsl.spv" "$shaders/scrollbar.ps.hlsl.metal"
od -An -v -tx1 "$shaders/scrollbar.ps.hlsl.metal" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$shaders/scrollbar.ps.hlsl.metal.inc"
desktop=()
if (( headless )); then
    flags+=(-DNYLA_HEADLESS)
else
    desktop=(-framework Cocoa -framework QuartzCore -framework CoreGraphics -framework AudioToolbox -framework GameController)
fi

"$compiler" -x objective-c++ -std=c++23 "${flags[@]}" -nostdinc++ -fno-exceptions -fno-rtti \
    -fno-threadsafe-statics -fno-strict-aliasing -fvisibility=hidden -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -I. -DRHI_NAMES=1 -I"$shaders" \
    nyla-term/unity.cc -o "$out/bin/nyla-term" -nostdlib++ -framework Metal -framework Foundation "${desktop[@]}"
