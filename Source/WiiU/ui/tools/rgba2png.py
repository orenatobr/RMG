#!/usr/bin/env python3
"""Converts the raw RGBA8 frames written by rmg_ui_demo (`log shot NAME`) into PNG files.

The demo writes <dir>/<name>.rgba: width * height * 4 bytes, row 0 is the bottom row (GL convention).
usage: rgba2png.py <shots-dir> <out-dir> [--width 1280]
Needs Pillow. Output keeps the aspect ratio and is never wider than --width.
"""
import argparse
import glob
import os

from PIL import Image


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("shots_dir")
    parser.add_argument("out_dir")
    parser.add_argument("--width", type=int, default=1280)
    parser.add_argument("--size", default="1920x1080", help="frame size written by the demo, WxH")
    args = parser.parse_args()

    width, height = (int(v) for v in args.size.lower().split("x"))
    os.makedirs(args.out_dir, exist_ok=True)
    count = 0
    for path in sorted(glob.glob(os.path.join(args.shots_dir, "*.rgba"))):
        with open(path, "rb") as handle:
            data = handle.read()
        if len(data) != width * height * 4:
            print(f"skip {path}: {len(data)} bytes, expected {width * height * 4}")
            continue
        image = Image.frombytes("RGBA", (width, height), data).transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        image = image.convert("RGB")
        if image.width > args.width:
            image = image.resize((args.width, round(image.height * args.width / image.width)), Image.Resampling.LANCZOS)
        name = os.path.splitext(os.path.basename(path))[0] + ".png"
        image.save(os.path.join(args.out_dir, name), optimize=True)
        count += 1
        print(f"wrote {os.path.join(args.out_dir, name)} {image.size}")
    print(f"{count} PNG file(s)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
