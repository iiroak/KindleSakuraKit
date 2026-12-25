#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
arm=${QEMU_ARM:-qemu-arm}
font=${SK_TEXT_TEST_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}
"$arm" build-arm-media/build/test-text "$font"
"$arm" build-arm-media/build/sakura-chart "$font" build-arm-media/chart-arm.pgm
python3 tests/image.py "$arm" build-arm-media/build/sakura-page
echo "ARM media tests passed (text, chart, image)."
ls -lh build-arm-media/sdk/bin/sakura-page build-arm-media/sdk/bin/sakura-chart
