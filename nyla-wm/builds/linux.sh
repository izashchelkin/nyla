#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/../.."
headless=
if [[ ${1:-} == --headless ]]; then
    headless=-headless
    shift
fi
profile=${1:-release}
out=${2:-nyla-wm/build}
case $profile in
    release)
        compiler=g++
        flags=(-O2 -DNDEBUG -fno-isolate-erroneous-paths-dereference -DRHI_VALIDATIONS=0)
        dxcmode=() ;;
    debug)
        compiler=clang++
        flags=(-O0 -g -DRHI_VALIDATIONS=1)
        dxcmode=(-Zi -Qembed_debug -Od) ;;
    *) exit 2 ;;
esac
flags+=(-std=c++23 -nostdinc++ -nostdlib++ -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off -fno-math-errno -fno-stack-protector -Werror=vla -fno-unwind-tables -fno-asynchronous-unwind-tables -fvisibility=hidden -fno-pie -no-pie -pthread)
flags+=(-DRHI_NAMES=1 -I.)
flags+=(-DMEMPAGE_SIZE=4096)
if [[ $(uname -m) == x86_64 ]]; then flags+=(-mavx2 -mfma -fcf-protection=none); fi
if [[ -z $headless ]]; then flags+=(-DBUILD_KMS); fi
flags+=(-I"$out/shaders/$profile")
flags+=("${@:3}")
mkdir -p "$out/bin" "$out/shaders/$profile"

for shader in \
    nyla-wm/shaders/window.vs.hlsl \
    nyla-wm/shaders/window.ps.hlsl \
    nyla-wm/shaders/system_load.vs.hlsl \
    nyla-wm/shaders/system_load.ps.hlsl \
    commons/ui/shaders/ui.vs.hlsl \
    commons/ui/shaders/ui.ps.hlsl
do
    file=$out/shaders/$profile/${shader##*/}
    stage=${shader%.hlsl}
    stage=${stage##*.}_6_0
    dxc "${dxcmode[@]}" -spirv -DSPIRV=1 -fspv-target-env=vulkan1.3 -fvk-use-dx-layout -fspv-reflect -T $stage -E main -Fo "$file.spv" "$shader"
    od -An -v -tx1 "$file.spv" | sed -E "s/ *([0-9a-f]{2})/0x\1,/g" > "$file.spv.inc"
done

"$compiler" "${flags[@]}" -DNYLA_HEADLESS nyla-wm/unity.cc -o "$out/bin/nyla-wm$headless" \
    -lm -ldl -Wl,--as-needed -linput -lxkbcommon -lgbm
