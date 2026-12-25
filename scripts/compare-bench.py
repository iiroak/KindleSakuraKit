#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compare two runs without confusing different scenarios or backends."""
import argparse
import json
from pathlib import Path

MATCH = ("schema", "backend", "scenario", "width", "height", "frames", "interval", "ghost_percent")

def metrics(report):
    if report["schema"] != 1 or report["backend"] not in {"simulated", "fbink"}:
        raise ValueError("unknown report type")
    if len(report["sequence"]) != report["frames"] or not report["frames"]:
        raise ValueError("inconsistent frame count")
    result = {k: report[k] for k in ("cpu_ns", "elapsed_ns", "peak_rss_kib", "submitted_pixels")}
    for phase in ("draw_ns", "present_ns", "frame_ns"):
        for stat in ("p50", "p95", "max"):
            result[f"{phase}.{stat}"] = report[phase][stat]
    for name, n in result.items():
        if type(n) is not int or n < 0:
            raise ValueError(f"invalid {name}")
    return result

def compare(a, b):
    for key in MATCH:
        if a[key] != b[key]:
            raise ValueError(f"cannot compare different {key}")
    left, right = metrics(a), metrics(b)
    if a["sequence"] != b["sequence"]:
        raise ValueError("different update sequences")
    return {
        key: {"before": n, "after": right[key],
              "change_pct": round((right[key] - n) * 100 / n, 2) if n else None}
        for key, n in left.items()
    }

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    try:
        data = compare(json.loads(args.before.read_text()), json.loads(args.after.read_text()))
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.error(str(exc))
    print(json.dumps(data, indent=2))
