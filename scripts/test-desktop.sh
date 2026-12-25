#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Use installed development packages, or stage them under /tmp on this
# Ubuntu 24.04 workstation without root (explicit --ubuntu-local only).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
out="$PWD/build-desktop"
cmake_args=()
if [[ ${1:-} == --ubuntu-local ]]; then
    shift
    scratch=$(mktemp -d "${TMPDIR:-/tmp}/ksk-desktop.XXXXXXXX")
    trap 'rm -rf -- "$scratch"' EXIT
    out="$scratch/build"
    sdl=${SK_SDL_LIBRARY:-"$PWD/../SakuraReader/runtime/emu/libs/libSDL3.so.0"}
    [[ -f "$sdl" ]] || { echo "Set SK_SDL_LIBRARY to a local SDL 3.4.0 shared library" >&2; exit 1; }
    sdl=$(realpath "$sdl")
    (
        cd "$scratch"
        apt-get download libturbojpeg0-dev libturbojpeg libpng-dev libpng16-16t64 \
            libwebp-dev libwebp7 libsharpyuv-dev libsharpyuv0 zlib1g-dev zlib1g \
            libfreetype-dev libfreetype6 libharfbuzz-dev libharfbuzz0b libbrotli-dev \
            libbrotli1 libgraphite2-dev libgraphite2-3 libglib2.0-dev libglib2.0-0t64 \
            libpcre2-dev fonts-dejavu-core
        for pkg in *.deb; do dpkg-deb -x "$pkg" deps; done
        git init -q sdl
        git -C sdl fetch --depth 1 --quiet https://github.com/libsdl-org/SDL.git a962f40bbba175e9716557a25d5d7965f134a3d3
        git -C sdl checkout -q FETCH_HEAD -- include
    )
    export PKG_CONFIG_SYSROOT_DIR="$scratch/deps"
    lib="$PKG_CONFIG_SYSROOT_DIR/usr/lib/x86_64-linux-gnu"
    export PKG_CONFIG_LIBDIR="$lib/pkgconfig"
    export LD_LIBRARY_PATH="$lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    cmake_args+=("-DSK_SDL_INCLUDE_DIR=$scratch/sdl/include" "-DSK_SDL_LIBRARY=$sdl"
        "-DSK_TEXT_TEST_FONT=$scratch/deps/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")
fi
cmake -S . -B "$out" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    -DSK_IMAGE=ON -DSK_TEXT=ON -DSK_SDL=ON "${cmake_args[@]}" "$@"
cmake --build "$out" -j2
ctest --test-dir "$out" --output-on-failure
mkdir -p build/diagnostics
cp "$out/chart.pgm" build/diagnostics/chart.pgm
export SDL_VIDEO_DRIVER=offscreen SDL_RENDER_DRIVER=software
"$out/sakura-emu" --size 1272x1696 --pgm "$out/chart.pgm" --snapshot build/diagnostics/display.pgm
cmp "$out/chart.pgm" build/diagnostics/display.pgm
"$out/sakura-emu" --size 1272x1696 --self-test --ghost 20 --capture build/diagnostics/gestures.pgm
for scene in pages ui raster; do
    "$out/sakura-bench" --scenario "$scene" --frames 24 >"build/diagnostics/$scene.json"
done
echo "Snapshots and results in build/diagnostics/"
