#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Test an ARMv7 glibc LuaJIT binary under QEMU, with no physical device.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
arm=${QEMU_ARM:-qemu-arm}
: "${QEMU_LD_PREFIX:?Set QEMU_LD_PREFIX to the ARM root containing lib/ld-linux-armhf.so.3}"
: "${ARM_LUAJIT:?Set ARM_LUAJIT to a trusted ARM hard-float LuaJIT executable file}"
build=${SK_ARMHF_BUILD:-"$PWD/build-armhf"}
cmake -S . -B "$build" -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/armhf.cmake" \
    -DCMAKE_BUILD_TYPE=MinSizeRel -DSK_BUILD_SHARED=ON "$@"
cmake --build "$build" --target sakurakit_shared -j2
export LUA_PATH='bindings/lua/?.lua;;'
# Copy ARM_LUAJIT into the build directory so DT_RPATH=$ORIGIN loads our freshly built libsakurakit.so.
cp -f "$ARM_LUAJIT" "$build/luajit-arm"
chmod +x "$build/luajit-arm"
run=("$arm" -L "$QEMU_LD_PREFIX" -E "LD_LIBRARY_PATH=$build" "$build/luajit-arm")
"${run[@]}" bindings/lua/test.lua
"${run[@]}" bindings/lua/demo.lua "$build/lua.pgm"
cmp build/lua.pgm "$build/lua.pgm"
echo "LuaJIT ARM output matches the host."
