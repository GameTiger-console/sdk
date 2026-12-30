"""Writes the icons that a program shows in its list of games as a C++ header.

Usage: icons.py out.h icon.png [icon.png ...]

Each icon is 48 by 48 pixels. The header defines listSprite, whose sprite i is the
i-th icon: ScreenInfo::icon in screens/registry.h. Include it in one file of the program.
Needs Pillow and NumPy, like pack.py.
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pack import ICON_SIZE, quantize, readIcon  # noqa: E402


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    icons = [readIcon(Path(path), ICON_SIZE).reshape(ICON_SIZE, ICON_SIZE, 4) for path in sys.argv[2:]]
    width, height = ICON_SIZE * len(icons), ICON_SIZE
    sheet = np.concatenate(icons, 1).reshape(-1, 4)
    pixels = quantize(sheet)
    colors, indexes = np.unique(pixels, axis=0, return_inverse=True)
    indexes = indexes.reshape(-1)
    lines = ["// Written by sdk/tools/icons.py, do not change", "#pragma once", "",
             '#include "engine/image.h"', ""]
    lines.append("static const Color listSpriteColors[] = {")
    lines += ["\tColor(0x%x, 0x%x, 0x%x)," % (r, g, b) for r, g, b, _ in colors]
    lines.append("};")
    lines.append("static const uint8_t listSpriteAlphas[] = {")
    lines += ["\t0x%x," % a for _, _, _, a in colors]
    lines.append("};")
    lines.append("static const uint8_t listSpritePixels[] = {")
    for y in range(height):
        lines.append(" " + "".join(" 0x%x," % i for i in indexes[y * width:(y + 1) * width]))
    lines.append("};")
    lines.append("static const uint16_t listSpriteFrames[] = {")
    lines += ["\t%d, 0, %d, %d," % (i * ICON_SIZE, ICON_SIZE, ICON_SIZE) for i in range(len(icons))]
    lines.append("};")
    lines.append("Image listSprite(Size2(%d, %d), listSpriteColors, listSpriteAlphas, listSpritePixels, listSpriteFrames);" % (width, height))
    Path(sys.argv[1]).write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
