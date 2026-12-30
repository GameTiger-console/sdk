#!/usr/bin/env python3
"""Makes a .tiger file, which the GameTiger firmware starts from the microSD card.

Usage: pack.py program.bin output.tiger app.json [data file and its address]...

The program is linked to the slot for games at 0x10200000, with linker/pico_flash_region.ld.
Its first 256 bytes, which are for the boot stage of the Pico SDK, are replaced by the header
in src/engine/applink.h. Data files are placed behind the program, at their addresses in the
flash. The entry on the menu of the firmware follows at the end, from app.json:

    {
        "name": "Doom",                      the name on the menu, up to 23 letters
        "text": "Shareware episode",         a line below it, up to 39 letters
        "accent": "#c83a1c",                 the color of the rings behind the icon
        "icon": "icon.png",                  48 x 48 pixels, with transparency
        "largeIcon": "icon-large.png",       96 x 96 pixels, for the selected entry
        "keys": [["A", "Shoot"], ...]        shown before the program starts. Without
                                             them, it starts at once.
    }

The paths of the icons are relative to app.json. Needs Pillow and NumPy.
"""

import json
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

ADDRESS = 0x10200000
HEADER_SIZE = 256
MAX_SIZE = 5111808 - 65536  # The slot, ROM_AREA_SIZE of the firmware, without its last block
MAGIC = 0x50414754  # APP_MAGIC
VERSION = 2  # APP_VERSION
NAME_SIZE = 24  # APP_NAME_SIZE
KEYS_SIZE = 208  # APP_KEYS_SIZE
INFO_MAGIC = 0x4E4F4349  # APP_INFO_MAGIC
TEXT_SIZE = 40  # APP_TEXT_SIZE
ICON_SIZE = 48  # APP_ICON_SIZE
LARGE_ICON_SIZE = 96  # APP_LARGE_ICON_SIZE


def text(app, key, size):
    value = app.get(key)
    if not isinstance(value, str) or not value:
        sys.exit(f"app.json needs a text for {key!r}")
    data = value.encode("ascii", errors="replace")
    if len(data) >= size or b"?" in data and "?" not in value:
        sys.exit(f"{key!r} has to be up to {size - 1} letters without accents: {value!r}")
    return data


def readKeys(app):
    keys = app.get("keys", [])
    if not isinstance(keys, list) or not all(isinstance(pair, list) and len(pair) == 2 for pair in keys):
        sys.exit('app.json needs the keys as a list of pairs, such as [["A", "Shoot"]]')
    lines = []
    for key, action in keys:
        if not key or not action or any(c in key + action for c in "\t\n"):
            sys.exit(f"The key {key!r} needs a text without tabs or new lines")
        lines.append(f"{key}\t{action}")
    data = "\n".join(lines).encode("ascii")
    if len(data) >= KEYS_SIZE:
        sys.exit(f"The text for the keys has {len(data)} bytes, but only {KEYS_SIZE - 1} fit")
    return data


def readIcon(path, size):
    image = Image.open(path).convert("RGBA")
    if image.size != (size, size):
        sys.exit(f"{path} has to be {size} x {size} pixels, not {image.width} x {image.height}")
    return np.asarray(image).reshape(-1, 4)


def quantize(pixels, colors=256):
    """One palette for both icons, of the colors and alphas the display can show. The
    same as quantizeSheet in tools/sprite.py of the firmware."""
    a = pixels.astype(float)
    a[:, 3] = np.round(a[:, 3] / 17) * 17
    a[:, :3] = np.round(a[:, :3] / 255 * [31, 63, 31]) / [31, 63, 31] * 255
    a[a[:, 3] == 0] = 0
    unique, inverse, counts = np.unique(a, axis=0, return_inverse=True, return_counts=True)
    if len(unique) > colors:
        scale = np.concatenate([unique[:, :3] * unique[:, 3:] / 255, unique[:, 3:]], 1)
        centers = scale[np.argsort(-counts, kind="stable")[:colors]].copy()
        for _ in range(30):
            near = np.concatenate([((part[:, None] - centers) ** 2).sum(2).argmin(1) for part in np.array_split(scale, 20)])
            for i in range(1, colors):
                own = near == i
                if own.any():
                    centers[i] = np.average(scale[own], axis=0, weights=counts[own])
        centers = np.concatenate([centers[:, :3] * 255 / np.maximum(centers[:, 3:], 1), centers[:, 3:]], 1)
        unique = centers[near]
    return unique[inverse.reshape(-1)].round().clip(0, 255).astype(np.uint8)


def makeInfo(app, folder):
    accent = app.get("accent", "")
    if not (isinstance(accent, str) and len(accent) == 7 and accent[0] == "#"):
        sys.exit('app.json needs an accent color such as "#c83a1c"')
    small = readIcon(folder / app.get("icon", ""), ICON_SIZE)
    large = readIcon(folder / app.get("largeIcon", ""), LARGE_ICON_SIZE)
    pixels = quantize(np.concatenate([small, large]))
    colors, indexes = np.unique(pixels, axis=0, return_inverse=True)
    palette = [(int(r) >> 3) | (int(g) >> 2) << 5 | (int(b) >> 3) << 11 for r, g, b, _ in colors]
    alphas = [int(a) for a in colors[:, 3]]
    padding = 256 - len(colors)
    return (struct.pack("<II40s", INFO_MAGIC, int(accent[1:], 16), text(app, "text", TEXT_SIZE))
            + struct.pack(f"<{len(palette)}H", *palette) + bytes(2 * padding)
            + bytes(alphas) + bytes(padding)
            + indexes.reshape(-1).astype(np.uint8).tobytes())


def main():
    if len(sys.argv) < 4 or len(sys.argv) % 2 == 1:
        sys.exit(__doc__)
    data = bytearray(Path(sys.argv[1]).read_bytes())
    appPath = Path(sys.argv[3])
    app = json.loads(appPath.read_text(encoding="utf-8"))
    name, keys = text(app, "name", NAME_SIZE), readKeys(app)
    info = makeInfo(app, appPath.parent)
    for path, address in zip(sys.argv[4::2], sys.argv[5::2]):
        offset = int(address, 0) - ADDRESS
        if offset < len(data):
            sys.exit(f"{path} would overwrite what is in front of it, which ends at {ADDRESS + len(data):#x}")
        data += b"\xff" * (offset - len(data))
        data += Path(path).read_bytes()
    if len(data) > MAX_SIZE:
        sys.exit(f"{len(data)} bytes are too many, there is space for {MAX_SIZE}")
    if len(data) < HEADER_SIZE + 8:
        sys.exit("The program is too small")
    stack, start = struct.unpack_from("<II", data, HEADER_SIZE)
    if not (0x20000000 < stack <= 0x20042000 and ADDRESS < start < ADDRESS + len(data)):
        sys.exit("The program is not linked to the slot for games")
    data[:HEADER_SIZE] = struct.pack(f"<6I{NAME_SIZE}s{KEYS_SIZE}s", MAGIC, VERSION, ADDRESS, len(data),
                                     zlib.crc32(data[HEADER_SIZE:]), len(info), name, keys)
    Path(sys.argv[2]).write_bytes(data + info)
    print(f"{sys.argv[2]}: {len(data)} bytes for the slot, {len(info)} for the menu")


if __name__ == "__main__":
    main()
