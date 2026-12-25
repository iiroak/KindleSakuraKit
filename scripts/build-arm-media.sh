#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Reproducible ARMv7 musl static build with SK_FBINK, SK_IMAGE and SK_TEXT.
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
out="$root/build-arm-media"
media="$out/media"
cache="${SK_MEDIA_CACHE:-$out/cache}"
build="$out/build"
sdk="$out/sdk"
fb_rev=c5235d1ba7d6b939924cca2508ec91f2e15eec03
image=messense/rust-musl-cross@sha256:dd494898259cf6981f9832bfd4437ddfc8393605164b3c242e4efe8a6bc30dfb
font="${SK_TEXT_TEST_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
rebuild_deps=0

for arg in "$@"; do
    case "$arg" in
        --rebuild-deps) rebuild_deps=1 ;;
        *) echo "Usage: $0 [--rebuild-deps]" >&2; exit 2 ;;
    esac
done

if [[ ! -f "$font" ]]; then
    echo "Test font not found: $font (set SK_TEXT_TEST_FONT)" >&2
    exit 1
fi

mkdir -p "$out" "$media/lib" "$media/include" "$cache" "$build" "$sdk"

if [[ -n "${FBINK_DIR:-}" ]]; then
    fb=$(cd "$FBINK_DIR" && pwd)
else
    fb=$(mktemp -d "${TMPDIR:-/tmp}/sakurakit-fbink.XXXXXXXX")
    trap 'rm -rf -- "$fb"' EXIT
    git init -q "$fb"
    git -C "$fb" fetch --quiet --depth=1 https://github.com/NiLuJe/FBInk.git "$fb_rev"
    git -C "$fb" checkout -q --detach FETCH_HEAD
fi
if [[ $(git -C "$fb" rev-parse HEAD) != "$fb_rev" ]] || ! git -C "$fb" diff --quiet HEAD --; then
    echo "Expected an unmodified FBInk checkout at $fb_rev" >&2
    exit 1
fi

fetch() {
    local file="$1" url="$2" sha="$3"
    local path="$cache/$file"
    if [[ ! -s "$path" ]]; then
        curl -fsSL -o "$path" "$url"
    fi
    local got
    got=$(sha256sum "$path" | awk '{print $1}')
    if [[ "$got" != "$sha" ]]; then
        echo "SHA-256 mismatch for $file: expected $sha, got $got" >&2
        exit 1
    fi
}

need_deps=0
if [[ "$rebuild_deps" -eq 1 ]]; then
    need_deps=1
else
    for lib in libz.a libpng16.a libturbojpeg.a libwebp.a libfreetype.a libharfbuzz.a; do
        if [[ ! -s "$media/lib/$lib" ]]; then
            need_deps=1
            break
        fi
    done
fi

if [[ "$need_deps" -eq 1 ]]; then
    fetch "zlib-1.3.1.tar.gz" \
        "https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz" \
        "9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23"
    fetch "libpng-1.6.44.tar.gz" \
        "https://github.com/pnggroup/libpng/archive/refs/tags/v1.6.44.tar.gz" \
        "0ef5b633d0c65f780c4fced27ff832998e71478c13b45dfb6e94f23a82f64f7c"
    fetch "libjpeg-turbo-3.0.4.tar.gz" \
        "https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.0.4/libjpeg-turbo-3.0.4.tar.gz" \
        "99130559e7d62e8d695f2c0eaeef912c5828d5b84a0537dcb24c9678c9d5b76b"
    fetch "libwebp-1.4.0.tar.gz" \
        "https://github.com/webmproject/libwebp/archive/refs/tags/v1.4.0.tar.gz" \
        "12af50c45530f0a292d39a88d952637e43fb2d4ab1883c44ae729840f7273381"
    fetch "freetype-2.13.3.tar.gz" \
        "https://github.com/freetype/freetype/archive/refs/tags/VER-2-13-3.tar.gz" \
        "bc5c898e4756d373e0d991bab053036c5eb2aa7c0d5c67e8662ddc6da40c4103"
    fetch "harfbuzz-10.1.0.tar.xz" \
        "https://github.com/harfbuzz/harfbuzz/releases/download/10.1.0/harfbuzz-10.1.0.tar.xz" \
        "6ce3520f2d089a33cef0fc48321334b8e0b72141f6a763719aaaecd2779ecb82"
fi

docker run --rm --network none --memory=1024m --cpus=2 --user "$(id -u):$(id -g)" \
    --name "sakurakit-arm-media-$(id -u)-$$" \
    -v "$root:/src:ro" \
    -v "$out:/src/build-arm-media" \
    -v "$media:/media" \
    -v "$cache:/cache:ro" \
    -v "$fb:/fb:ro" \
    -v "$font:/fonts/DejaVuSans.ttf:ro" \
    -e NEED_DEPS="$need_deps" \
    -w /src "$image" sh -ec '
set -eu
CC=armv7-unknown-linux-musleabihf-gcc
CXX=armv7-unknown-linux-musleabihf-g++
AR=armv7-unknown-linux-musleabihf-ar
cm() {
    local src="$1" bld="$2"; shift 2
    cmake -S "$src" -B "$bld" \
        -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=armv7 \
        -DCMAKE_C_COMPILER="$CC" -DCMAKE_INSTALL_PREFIX=/media -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_PREFIX_PATH=/media \
        -DCMAKE_C_FLAGS="-ffunction-sections -fdata-sections" "$@"
}

if [ "$NEED_DEPS" = "1" ]; then
    WORK=/tmp/sk-media-build
    rm -rf "$WORK"
    mkdir -p "$WORK"

    # 1. zlib 1.3.1
    if [ ! -s /media/lib/libz.a ]; then
        tar -xf /cache/zlib-1.3.1.tar.gz -C "$WORK"
        cm "$WORK/zlib-1.3.1" "$WORK/b-zlib" \
            -DBUILD_SHARED_LIBS=OFF -DZLIB_BUILD_EXAMPLES=OFF
        cmake --build "$WORK/b-zlib" -j2 --target zlibstatic
        cp "$WORK/b-zlib/libz.a" /media/lib/libz.a
        cp "$WORK/zlib-1.3.1/zlib.h" "$WORK/b-zlib/zconf.h" /media/include/
    fi

    # 2. libpng 1.6.44
    if [ ! -s /media/lib/libpng16.a ]; then
        tar -xf /cache/libpng-1.6.44.tar.gz -C "$WORK"
        cm "$WORK/libpng-1.6.44" "$WORK/b-png" \
            -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF \
            -DPNG_ARM_NEON=off \
            -DZLIB_INCLUDE_DIR=/media/include -DZLIB_LIBRARY=/media/lib/libz.a
        cmake --build "$WORK/b-png" -j2
        cmake --install "$WORK/b-png"
        rm -f /media/lib/libpng*.so*
    fi

    # 3. libjpeg-turbo 3.0.4
    if [ ! -s /media/lib/libturbojpeg.a ]; then
        tar -xf /cache/libjpeg-turbo-3.0.4.tar.gz -C "$WORK"
        cm "$WORK/libjpeg-turbo-3.0.4" "$WORK/b-jpeg" \
            -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_TURBOJPEG=ON -DWITH_SIMD=ON \
            -DWITH_JPEG8=ON
        cmake --build "$WORK/b-jpeg" -j2
        cmake --install "$WORK/b-jpeg"
        rm -f /media/lib/libjpeg*.so* /media/lib/libturbojpeg*.so*
    fi

    # 4. libwebp 1.4.0
    if [ ! -s /media/lib/libwebp.a ]; then
        tar -xf /cache/libwebp-1.4.0.tar.gz -C "$WORK"
        cm "$WORK/libwebp-1.4.0" "$WORK/b-webp" \
            -DBUILD_SHARED_LIBS=OFF \
            -DWEBP_BUILD_ANIM_UTILS=OFF -DWEBP_BUILD_CWEBP=OFF -DWEBP_BUILD_DWEBP=OFF \
            -DWEBP_BUILD_GIF2WEBP=OFF -DWEBP_BUILD_IMG2WEBP=OFF -DWEBP_BUILD_VWEBP=OFF \
            -DWEBP_BUILD_WEBPINFO=OFF -DWEBP_BUILD_LIBWEBPMUX=OFF -DWEBP_BUILD_WEBPMUX=OFF \
            -DWEBP_BUILD_EXTRAS=OFF -DWEBP_BUILD_LIBWEBPDECODER=OFF
        cmake --build "$WORK/b-webp" -j2
        cmake --install "$WORK/b-webp"
    fi

    # 5. FreeType 2.13.3
    if [ ! -s /media/lib/libfreetype.a ]; then
        tar -xf /cache/freetype-2.13.3.tar.gz -C "$WORK"
        cm "$WORK/freetype-VER-2-13-3" "$WORK/b-ft" \
            -DBUILD_SHARED_LIBS=OFF \
            -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_HARFBUZZ=ON \
            -DFT_REQUIRE_ZLIB=ON -DFT_REQUIRE_PNG=ON \
            -DZLIB_INCLUDE_DIR=/media/include -DZLIB_LIBRARY=/media/lib/libz.a \
            -DPNG_PNG_INCLUDE_DIR=/media/include -DPNG_LIBRARY=/media/lib/libpng16.a
        cmake --build "$WORK/b-ft" -j2
        cmake --install "$WORK/b-ft"
    fi

    # 6. HarfBuzz 10.1.0 (official single-file amalgamation)
    if [ ! -s /media/lib/libharfbuzz.a ]; then
        tar -xf /cache/harfbuzz-10.1.0.tar.xz -C "$WORK"
        $CXX -std=c++11 -Os -fno-exceptions -fno-rtti -fno-threadsafe-statics \
            -ffunction-sections -fdata-sections -DHAVE_FREETYPE=1 \
            -I/media/include/freetype2 -I"$WORK/harfbuzz-10.1.0/src" \
            -c "$WORK/harfbuzz-10.1.0/src/harfbuzz.cc" -o "$WORK/harfbuzz.o"
        $AR rcs /media/lib/libharfbuzz.a "$WORK/harfbuzz.o"
        mkdir -p /media/include/harfbuzz
        cp "$WORK/harfbuzz-10.1.0/src"/hb*.h /media/include/harfbuzz/
    fi
    rm -rf "$WORK"
fi

cmake -S /src -B /src/build-arm-media/build \
    -DCMAKE_TOOLCHAIN_FILE=/src/cmake/armv7-musl.cmake \
    -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DSK_FBINK=ON -DFBINK_DIR=/fb \
    -DSK_IMAGE=ON -DSK_TEXT=ON -DSK_MEDIA_PREFIX=/media \
    -DBUILD_TESTING=ON -DSK_TEXT_TEST_FONT=/fonts/DejaVuSans.ttf
cmake --build /src/build-arm-media/build -j2
cmake --install /src/build-arm-media/build --strip --prefix /src/build-arm-media/sdk
'
echo "Built static ARMv7 media SDK at $sdk"
ls -lh "$sdk/bin/sakura-page" "$sdk/bin/sakura-chart"
