#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
arm=${QEMU_ARM:-qemu-arm}
for suite in core panel input raster layout device mem prefetch loop power touch ui kindle; do
    "$arm" "build-arm/test-$suite"
done
python3 tests/bench.py "$arm" build-arm/sakura-bench
"$arm" build-arm/cargo/armv7-unknown-linux-musleabihf/release/examples/list build-arm/list.pgm
cmp build/list.pgm build-arm/list.pgm
echo "ARM tests passed. Rust output matches the host."
