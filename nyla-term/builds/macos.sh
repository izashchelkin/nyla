#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/../.."
headless=
if [[ ${1:-} == --headless ]]; then
    headless=-headless
    shift
fi
profile=${1:-release}
out=${2:-nyla-term/build}
case $profile in
    release)
        compiler=clang++
        flags=(-O2 -DNDEBUG -DRHI_VALIDATIONS=0)
        dxcmode=() ;;
    debug)
        compiler=clang++
        flags=(-O0 -g -DRHI_VALIDATIONS=1)
        dxcmode=(-Zi -Qembed_debug -Od) ;;
    *) exit 2 ;;
esac
flags+=(-std=c++23 -nostdinc++ -nostdlib++ -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -fvisibility=hidden -fno-objc-exceptions)
flags+=(-DRHI_NAMES=1 -I.)
sdk=$(xcrun --sdk macosx --show-sdk-path)
flags+=(-isysroot "$sdk" -DMEMPAGE_SIZE="$(getconf PAGESIZE)")
if [[ $(uname -m) == x86_64 ]]; then flags+=(-mavx2 -mfma); fi
if [[ -n $headless ]]; then flags+=(-DNYLA_HEADLESS); fi
flags+=(-I"$out/shaders/$profile")
flags+=("${@:3}")
mkdir -p "$out/bin" "$out/shaders/$profile"

dxc=deps/dxc/macos/bin/dxc
if [[ ! -x $dxc ]]; then dxc=dxc; fi
cross=$PWD/deps/spirv-cross/macos
if [[ ! -d $cross ]]; then cross=$(brew --prefix spirv-cross); fi
clang++ -isysroot "$sdk" -std=c++23 -nostdinc++ -nostdlib++ -O2 -DNDEBUG -DNYLA_HEADLESS -I. -I"$cross/include/spirv_cross" tools/metal/spirv_to_metal.cc \
    -L"$cross/lib" -lspirv-cross-c-shared -Wl,-rpath,"$cross/lib" -o "$out/spirv_to_metal"
for shader in \
    nyla-term/frontend/shaders/cell.vs.hlsl \
    nyla-term/frontend/shaders/scrollbar.vs.hlsl \
    nyla-term/frontend/shaders/scrollbar.ps.hlsl \
    commons/cells/shaders/cell.ps.hlsl \
    commons/cells/shaders/cell_lcd.ps.hlsl
do
    file=$out/shaders/$profile/${shader##*/}
    stage=${shader%.hlsl}
    stage=${stage##*.}_6_0
    "$dxc" "${dxcmode[@]}" -spirv -DSPIRV=1 -fspv-target-env=vulkan1.3 -fvk-use-dx-layout -fspv-reflect -T $stage -E main -Fo "$file.spv" "$shader"
    "$out/spirv_to_metal" "$file.spv" "$file.metal"
    od -An -v -tx1 "$file.metal" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$file.metal.inc"
done

"$compiler" "${flags[@]}" -DNYLA_HEADLESS -DBUILD_BACKEND -x objective-c++ nyla-term/unity.cc -x none -o "$out/bin/nyla-term-backend" \
    -Wl,-dead_strip_dylibs -framework Cocoa -framework QuartzCore -framework CoreGraphics -framework Metal -framework Foundation

"$compiler" "${flags[@]}" -x objective-c++ nyla-term/unity.cc -x none -o "$out/bin/nyla-term$headless" \
    -Wl,-dead_strip_dylibs -framework Cocoa -framework QuartzCore -framework CoreGraphics -framework Metal -framework Foundation
