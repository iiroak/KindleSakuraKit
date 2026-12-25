# SPDX-License-Identifier: GPL-3.0-only
"""Verify the public SakuraBench CLI on a simulated display, never /dev/fb0."""
from pathlib import Path
import json
import subprocess
import sys
import tempfile

def run(*args, success=True):
    result = subprocess.run([*sys.argv[1:], *args], capture_output=True, timeout=30)
    if not success:
        assert result.returncode != 0 and not result.stdout, result
        return
    assert result.returncode == 0, result.stderr
    data = json.loads(result.stdout)
    assert data["schema"] == 1 and data["backend"] == "simulated"
    for metric in ["draw_ns", "present_ns", "frame_ns"]:
        stat = data[metric]
        assert 0 <= stat["p50"] <= stat["p95"] <= stat["max"]
    return data

with tempfile.TemporaryDirectory(prefix="sakura-bench-") as directory:
    path = Path(directory) / "last.pgm"
    base = ["--width", "32", "--height", "48", "--snapshot", str(path)]
    data = run(*base)
    assert data["sequence"] == "FPPPPP" * 4
    assert data["updates"] == dict(page=20, ui=0, clean=4)
    assert data["submitted_pixels"] == 32 * 48 * 24
    header = b"P5\n32 48\n255\n"
    assert path.read_bytes() == header + b"".join(bytes([17 * k]) * 96 for k in reversed(range(16)))
    assert run(*base, "--interval", "0", "--frames", "3")["sequence"] == "FPP"
    assert run(*base, "--interval", "1", "--frames", "3")["sequence"] == "FFF"
    assert run(*base, "--frames", "2", "--ghost", "20")["sequence"] == "FP"
    assert path.read_bytes()[len(header)] == 204
    data = run(*base, "--scenario", "ui", "--frames", "9")
    assert data["sequence"] == "F" + "U" * 8
    assert data["submitted_pixels"] == 32 * 48 + 8 * 8 * 12
    data = run(*base, "--scenario", "raster", "--frames", "4")
    assert data["scenario"] == "raster"
    raster = path.read_bytes()[len(header):]
    assert len(raster) == 32 * 48 and set(raster) == set(range(0, 256, 17))
    data = run("--profile", "pw11", "--frames", "2")
    assert data["profile"] == "pw11" and data["width"] == 1236 and data["height"] == 1648
    assert isinstance(data["rss_start_kib"], int) and isinstance(data["rss_end_kib"], int)
    assert data["rss_end_kib"] >= data["rss_start_kib"] >= 0
    data = run(*base, "--scenario", "manga", "--frames", "3")
    assert data["scenario"] == "manga" and data["sequence"] == "FPP"
    assert data["submitted_pixels"] == 32 * 48 * 3
    data = run(*base, "--scenario", "idle", "--frames", "10")
    assert data["scenario"] == "idle" and data["sequence"] == "F" + "U" * 9
    assert data["submitted_pixels"] == 32 * 48
    assert data["cpu_ns"] < data["elapsed_ns"], data
    run("--snapshot", directory, success=False)
for args in [("--frames", "0"), ("--frames", "65536"), ("--width", "-1"),
             ("--height", "99999999999999"), ("--scenario", "not-a-scene"),
             ("--profile", "unknown"),
             ("--width", "65535", "--height", "65535"), ("--ghost", "101"),
             ("--frames",), ("--bad-option", "1")]:
    run(*args, success=False)

with tempfile.TemporaryDirectory(prefix="sakura-compare-") as directory:
    a, b = [Path(directory) / name for name in ("a.json", "b.json")]
    data = run("--width", "32", "--height", "48", "--frames", "2")
    data["cpu_ns"] = 400
    a.write_text(json.dumps(data))
    data["cpu_ns"] = 300
    b.write_text(json.dumps(data))
    compare = [sys.executable, Path(__file__).resolve().parents[1] / "scripts/compare-bench.py", a, b]
    assert json.loads(subprocess.check_output(compare))["cpu_ns"]["change_pct"] == -25
    assert subprocess.run([*compare, "--max-regression-pct", "5"], capture_output=True).returncode == 0
    data["cpu_ns"] = 500
    b.write_text(json.dumps(data))
    reg = subprocess.run([*compare, "--max-regression-pct", "10"], capture_output=True)
    assert reg.returncode == 1 and json.loads(reg.stdout)["cpu_ns"]["change_pct"] == 25
    data["backend"] = "fbink"
    b.write_text(json.dumps(data))
    assert subprocess.run(compare, capture_output=True).returncode == 2
