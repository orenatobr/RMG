"""Generates the .wuhb bundle images (icon, TV and DRC boot screens) and the meta values.

Run on the host with Pillow:

    python3 Source/WiiU/assets/tools/make_assets.py

Outputs (all under Source/WiiU/assets/):
    iconTex.tga      128x128   app icon
    bootTvTex.tga    1280x720  TV boot screen
    bootDrcTex.tga   854x480   GamePad boot screen
    meta.xml                   bundle metadata values (for wuhbtool flags and reference)

Every drawing is procedural. The only font is Rubik (SIL OFL 1.1), vendored under assets/fonts.
"""

from __future__ import annotations

import logging
import math
import pathlib
import random
from typing import Sequence

from PIL import Image, ImageDraw, ImageFont

LOG = logging.getLogger("make_assets")

ROOT = pathlib.Path(__file__).resolve().parents[1]
FONT = ROOT / "fonts" / "Rubik-Variable.ttf"

CHARCOAL = (27, 28, 34)
SURFACE = (38, 40, 49)
N64_RED = (220, 38, 38)
N64_BLUE = (37, 99, 235)
N64_GREEN = (34, 197, 94)
N64_YELLOW = (250, 204, 21)
TEXT = (244, 245, 247)
MUTED = (184, 188, 200)
N64_COLORS: Sequence[tuple[int, int, int]] = (N64_RED, N64_BLUE, N64_GREEN, N64_YELLOW, N64_RED, N64_BLUE)


def facet_gem(draw: ImageDraw.ImageDraw, cx: float, cy: float, radius: float, spin: float) -> None:
    """Draws the six-facet gem used across the UI, in the N64 palette."""
    squeeze = 0.35 + 0.65 * abs(math.cos(spin))
    step = math.pi / 3.0
    for i, color in enumerate(N64_COLORS):
        a0 = step * i
        a1 = a0 + step
        facing = 0.5 + 0.5 * math.cos(a0 + spin)
        k = 0.45 + 0.55 * facing
        shaded = tuple(int(c * k) for c in color)
        points = [
            (cx, cy),
            (cx + radius * squeeze * math.cos(a0), cy + radius * math.sin(a0)),
            (cx + radius * squeeze * math.cos(a1), cy + radius * math.sin(a1)),
        ]
        draw.polygon(points, fill=shaded)


def backdrop(width: int, height: int, seed: int) -> Image.Image:
    """Charcoal background with faint faceted triangles."""
    img = Image.new("RGB", (width, height), CHARCOAL)
    draw = ImageDraw.Draw(img, "RGBA")
    rng = random.Random(seed)
    for _ in range(14):
        x = rng.uniform(0, width)
        y = rng.uniform(0, height)
        w = rng.uniform(0.15, 0.35) * width
        h = rng.uniform(0.15, 0.35) * height
        color = rng.choice(N64_COLORS)
        draw.polygon([(x, y), (x + w, y + h * 0.25), (x + w * 0.35, y + h)], fill=color + (14,))
    return img


def boot_image(width: int, height: int, title: str, path: pathlib.Path) -> None:
    """Writes a boot screen: backdrop, gem on the left, title and subtitle on the right."""
    img = backdrop(width, height, seed=width)
    draw = ImageDraw.Draw(img)
    gem_r = min(width, height) * 0.26
    facet_gem(draw, width * 0.28, height * 0.5, gem_r, spin=0.6)
    title_font = ImageFont.truetype(str(FONT), int(height * 0.095))
    sub_font = ImageFont.truetype(str(FONT), int(height * 0.045))
    x = width * 0.52
    draw.text((x, height * 0.36), title, font=title_font, fill=TEXT, anchor="ls")
    draw.text((x, height * 0.36 + height * 0.075), "Rosalie's Mupen GUI on Wii U", font=sub_font, fill=MUTED, anchor="ls")
    img.save(path, format="TGA")
    LOG.info("wrote %s (%dx%d)", path, width, height)


def icon(path: pathlib.Path) -> None:
    """Writes the 128x128 app icon: a charcoal tile with a gem."""
    img = Image.new("RGBA", (128, 128), CHARCOAL + (255,))
    draw = ImageDraw.Draw(img)
    draw.rectangle((4, 4, 123, 123), outline=SURFACE + (255,), width=3)
    facet_gem(draw, 64, 64, 44, spin=0.5)
    img.save(path, format="TGA")
    LOG.info("wrote %s (128x128)", path)


def meta_xml(path: pathlib.Path) -> None:
    """Writes the metadata values used for wuhbtool flags. The UI does not read these."""
    text = """<?xml version="1.0" encoding="UTF-8"?>
<!-- Metadata for the RMG Wii U bundle. Values are passed to wuhbtool as --name, --short-name and --author. -->
<app>
  <name>RMG Wii U</name>
  <short_name>RMG</short_name>
  <author>Rosalie241 (RMG); mupen64plus team; GLideN64 authors; Wii U (Aroma) port</author>
</app>
"""
    path.write_text(text)
    LOG.info("wrote %s", path)


def main() -> None:
    logging.basicConfig(level=logging.INFO, format="%(levelname)s %(message)s")
    out = ROOT
    icon(out / "iconTex.tga")
    boot_image(1280, 720, "RMG WII U", out / "bootTvTex.tga")
    boot_image(854, 480, "RMG WII U", out / "bootDrcTex.tga")
    meta_xml(out / "meta.xml")


if __name__ == "__main__":
    main()
