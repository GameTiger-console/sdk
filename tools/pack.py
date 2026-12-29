#!/usr/bin/env python3
"""Makes a .tiger file, which the GameTiger firmware starts from the microSD card.

Usage: pack.py program.bin output.tiger keys.txt [data file and its address]...

The program is linked to the slot for games at 0x10200000, with linker/pico_flash_region.ld.
Its first 256 bytes, which are for the boot stage of the Pico SDK, are replaced by the header
in src/engine/applink.h. keys.txt has a line for each key, with a tab between the key and
what it does, such as "A<tab>Shoot". The firmware shows them before the program starts.
Data files are placed behind the program, at their addresses in the flash.
"""

import struct
import sys
import zlib
from pathlib import Path

ADDRESS = 0x10200000
HEADER_SIZE = 256
MAX_SIZE = 5111808 - 65536  # The slot, ROM_AREA_SIZE of the firmware, without its last block
MAGIC = 0x50414754  # APP_MAGIC
VERSION = 1  # APP_VERSION


def readKeys(path):
    lines = [line for line in Path(path).read_text(encoding="ascii").splitlines() if line]
    for line in lines:
        if line.count("\t") != 1:
            sys.exit(f"{path}: each line needs one tab between the key and what it does: {line!r}")
    keys = "\n".join(lines).encode("ascii")
    if len(keys) >= 236:
        sys.exit(f"{path}: the text for the keys is too long")
    return keys


def main():
    if len(sys.argv) < 4 or len(sys.argv) % 2 == 1:
        sys.exit(__doc__)
    data = bytearray(Path(sys.argv[1]).read_bytes())
    keys = readKeys(sys.argv[3])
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
    data[:HEADER_SIZE] = struct.pack("<5I236s", MAGIC, VERSION, ADDRESS, len(data), zlib.crc32(data[HEADER_SIZE:]), keys)
    Path(sys.argv[2]).write_bytes(data)
    print(f"{sys.argv[2]}: {len(data)} bytes")


if __name__ == "__main__":
    main()
