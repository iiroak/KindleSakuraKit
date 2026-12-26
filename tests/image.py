# SPDX-License-Identifier: GPL-3.0-only
"""End-to-end decoder tests on generated in-memory patterns."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image

def render(path, w, h, *extra, error=False):
    target = path.with_suffix(".pgm")
    target.unlink(missing_ok=True)
    run = subprocess.run([*sys.argv[1:], str(path), str(target), "--width", str(w),
                          "--height", str(h), *extra], capture_output=True, timeout=10)
    if error:
        assert run.returncode in (1, 2) and not target.exists(), run
        return
    assert run.returncode == 0, run.stderr
    with Image.open(target) as output:
        assert output.size == (w, h) and output.mode == "L"
        return json.loads(run.stdout), output.copy()

with tempfile.TemporaryDirectory(prefix="sakura-decode-") as temp:
    folder = Path(temp)
    pattern = Image.new("L", (32, 48), 255)
    pattern.paste(0, (0, 0, 16, 24))
    pattern.paste(85, (16, 0, 32, 24))
    pattern.paste(170, (0, 24, 16, 48))
    for fmt in ["PNG", "WEBP", "JPEG"]:
        path = folder / (fmt + ".dat")
        pattern.save(path, format=fmt, lossless=True, quality=100)
        info, page = render(path, 32, 48)
        assert info["decoded"] == [32, 48]
        assert list(page.getdata()) == list(pattern.getdata())
        info, page = render(path, 24, 16, "--rotate", "90", "--dither")
        assert info["fit"] == [0, 0, 24, 16]
        assert info["decoded"] == ([32, 48] if fmt == "PNG" else [16, 24])
        assert page.getpixel((2, 2)) == 170 and page.getpixel((20, 2)) == 0
        assert all(g % 17 == 0 for g in page.getdata())
        _, page = render(path, 64, 48, "--nearest")
        assert page.getpixel((0, 0)) == 255 and page.getpixel((16, 0)) == 0
        data = path.read_bytes()
        path.write_bytes(data[:len(data)//2])
        render(path, 32, 48, error=True)
    for fmt in ["PNG", "WEBP"]:
        path = folder / fmt
        layer = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
        layer.paste((0, 0, 0, 255), (8, 0, 16, 16))
        layer.save(path, format=fmt, lossless=True)
        _, page = render(path, 16, 16)
        assert page.getpixel((1, 1)) == 255 and page.getpixel((12, 1)) == 0
    # First frame of what moves, GIF interlaced or not, and inverted CMYK.
    halves = Image.new("RGB", (16, 16), (255, 255, 255))
    halves.paste((0, 0, 0), (0, 0, 8, 16))
    later = [Image.new("RGB", (16, 16), (128, 128, 128))]
    for name, image, options in [
            ("gif", halves.quantize(2), {"format": "GIF", "interlace": 0}),
            ("gif-i", halves.quantize(2), {"format": "GIF", "interlace": 1}),
            ("webp-a", halves, {"format": "WEBP", "save_all": True, "append_images": later, "lossless": True}),
            ("cmyk", halves.convert("CMYK"), {"format": "JPEG", "quality": 95})]:
        path = folder / name
        image.save(path, **options)
        _, page = render(path, 16, 16)
        assert page.getpixel((2, 12)) < 16 and page.getpixel((13, 3)) > 239, name
        data = path.read_bytes()
        path.write_bytes(data[:len(data)//2])
        render(path, 16, 16, error=True)
    path = folder / "large"
    Image.new("L", (1200, 1200)).save(path, format="PNG")
    render(path, 16, 16, "--budget-mib", "1", error=True)
    render(path, 16, 16, "--rotate", "91", error=True)
    path.write_bytes(b"not an image!" * 64)
    render(path, 16, 16, error=True)
    render(folder / "absent", 16, 16, error=True)
