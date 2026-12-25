#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
arm=${QEMU_ARM:-qemu-arm}
"$arm" build-arm/test-core
"$arm" build-arm/test-kindle
"$arm" build-arm/cargo/armv7-unknown-linux-musleabihf/release/examples/list build-arm/list.pgm
cmp build/list.pgm build-arm/list.pgm
echo "ARM tests passed. Rust output matches the host."
