#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Run from any directory. Only the output directory is writable in Docker.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
out="$root/build-arm"
rev=c5235d1ba7d6b939924cca2508ec91f2e15eec03
image=messense/rust-musl-cross@sha256:dd494898259cf6981f9832bfd4437ddfc8393605164b3c242e4efe8a6bc30dfb
mkdir -p "$out"
if [[ -n "${FBINK_DIR:-}" ]]; then
    fb=$(cd "$FBINK_DIR" && pwd)
else
    fb=$(mktemp -d "${TMPDIR:-/tmp}/sakurakit-fbink.XXXXXXXX")
    trap 'rm -rf -- "$fb"' EXIT
    git init -q "$fb"
    git -C "$fb" fetch --quiet --depth=1 https://github.com/NiLuJe/FBInk.git "$rev"
    git -C "$fb" checkout -q --detach FETCH_HEAD
fi
if [[ $(git -C "$fb" rev-parse HEAD) != "$rev" ]] || ! git -C "$fb" diff --quiet HEAD --; then
    echo "Expected an unmodified FBInk checkout at $rev" >&2
    exit 1
fi
docker run --rm --network none --memory=768m --cpus=2 --user "$(id -u):$(id -g)" \
    --name "sakurakit-arm-$(id -u)-$$" -v "$root:/src:ro" -v "$out:/src/build-arm" \
    -v "$fb:/fb:ro" -w /src "$image" sh -ec '
    cmake -S . -B build-arm -DCMAKE_TOOLCHAIN_FILE=/src/cmake/armv7-musl.cmake \
        -DCMAKE_BUILD_TYPE=MinSizeRel -DSK_FBINK=ON -DFBINK_DIR=/fb -DBUILD_TESTING=ON
    cmake --build build-arm -j2
    cmake --install build-arm --strip --prefix /src/build-arm/sdk
    SK_LIB_DIR=/src/build-arm cargo build --locked --offline --release \
        --manifest-path bindings/rust/Cargo.toml --target-dir build-arm/cargo --example list
'
