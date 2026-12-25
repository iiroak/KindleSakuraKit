#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
cmake -S . -B build -DBUILD_TESTING=ON -DSK_BUILD_SHARED=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
args=(--offline --locked --manifest-path bindings/rust/Cargo.toml --target-dir build/cargo)
cargo test "${args[@]}"
cargo run "${args[@]}" --example list -- build/list.pgm
lua=${LUAJIT:-luajit}
if [[ -z "${LUAJIT:-}" ]] && ! command -v luajit >/dev/null; then
    lua=../SakuraReader/runtime/emu/luajit
fi
export LD_LIBRARY_PATH="$PWD/build${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export LUA_PATH='bindings/lua/?.lua;;'
"$lua" bindings/lua/test.lua
"$lua" bindings/lua/demo.lua build/lua.pgm
