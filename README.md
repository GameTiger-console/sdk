# GameTiger SDK

What the [GameTiger](https://github.com/codetiger/GameTiger) firmware and the separate programs for the console share: the board, how a program and the firmware work together, the driver for the microSD card, and the fonts of the menus. The firmware, [Doom](https://github.com/GameTiger-console/doom) and the [PC emulator](https://github.com/GameTiger-console/x86) have it as the submodule `sdk`, each at the version it was tested with.

It is not the [Pico SDK](https://github.com/raspberrypi/pico-sdk), which all of them need as well.

| Path | What it is |
|---|---|
| `boards/gametiger_rp2040.h` | The board for the Pico SDK: `PICO_BOARD=gametiger_rp2040`, with this folder in `PICO_BOARD_HEADER_DIRS` |
| `src/board_config.h` | The pins of the display, keys, speaker, card and battery |
| `src/engine/applink.h` | How the firmware and a program in the slot for games start each other, and the format of a `.tiger` file: its header and its entry on the home screen |
| `src/engine/crc32.h` | The CRC-32 of the program, which the header has |
| `src/engine/color.h` | The colors of the display |
| `src/drivers/sdbus.*`, `src/drivers/sdcard.*` | The driver for the microSD card, with a PIO program, as the pins cannot use the built-in SPI |
| `src/engine/storage.*`, `third_party/fatfs` | Files on the card, with FatFs |
| `assets/generated/fonts.h` | The fonts of the menus, made by `tools/font.py` from `assets/fonts` |
| `linker/pico_flash_region.ld` | Links a program to the slot for games, at 0x10200000 |
| `tools/pack.py` | Makes the `.tiger` file from the binary of a program and its `app.json` |

## Using it

Add it as a submodule, then use its folders in the build:

```sh
git submodule add https://github.com/GameTiger-console/sdk.git sdk
```

```cmake
set(PICO_BOARD gametiger_rp2040)
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/sdk/boards)
# ... pico_sdk_init() and add_executable(program ...)
target_include_directories(program PRIVATE sdk/src sdk/assets sdk/third_party)
pico_add_linker_script_override_path(program ${CMAKE_CURRENT_LIST_DIR}/sdk/linker)
# For files on the card
target_sources(program PRIVATE sdk/src/drivers/sdbus.cpp sdk/src/drivers/sdcard.cpp sdk/src/engine/storage.cpp
    sdk/third_party/fatfs/ff.c sdk/third_party/fatfs/ffunicode.c)
pico_generate_pio_header(program ${CMAKE_CURRENT_LIST_DIR}/sdk/src/drivers/sdbus.pio)
```

The files include each other as `"engine/applink.h"`, `"drivers/sdcard.h"` and `"fatfs/ff.h"`, so the include folders are `src`, `assets` and `third_party`.

Then make the file for the card. The firmware knows nothing about a program: its entry on the home screen comes from the file, which `pack.py` makes from an `app.json` such as this one:

```json
{
    "name": "Doom",
    "text": "The shareware episode",
    "accent": "#c83a1c",
    "icon": "assets/icon.png",
    "largeIcon": "assets/icon-large.png",
    "keys": [
        ["Arrows", "Walk and turn"],
        ["A", "Shoot, Enter"]
    ]
}
```

| Field | What it is |
|---|---|
| `name` | The name on the home screen and above the keys, up to 23 letters |
| `text` | The line below the name, up to 39 letters |
| `accent` | The color of the rings behind the icon |
| `icon`, `largeIcon` | PNG files with transparency, 48 x 48 and 96 x 96 pixels, relative to `app.json`. They share 256 colors. |
| `keys` | Shown before the program starts, up to 207 bytes in all |

```sh
python3 sdk/tools/pack.py build/program.bin build/program.tiger app.json [data file and its address]...
```

`pack.py` needs Pillow and NumPy (`pip install pillow numpy`, or `apt install python3-pil python3-numpy`). Players copy the file to the folder `apps` on the card, and it appears on the home screen.

The [Developer Guide](https://github.com/codetiger/GameTiger/blob/main/docs/dev_guide.md#separate-programs) of GameTiger describes how the firmware starts a program, and which parts of the flash it may use.

## Changing it

A change here reaches the firmware and the programs only when they move their submodule to it. Commit and push it here first, then update the submodule in each of them, and build and test them there: their tests cover this code. `src/engine/applink.h` is the agreement between the firmware and the programs, so raise `APP_VERSION` when it changes in a way that older programs do not follow. The firmware shows files with another version on the home screen, but does not start them. Version 2 added the name and the icons.

`tools/font.py` needs Pillow. Run it after changing the fonts, and commit `assets/generated/fonts.h`.

Only the RP2040 of the V3 board is supported so far.

## License

MIT, see [LICENSE](LICENSE). FatFs and the fonts keep their own licenses, see [THIRD_PARTY.md](THIRD_PARTY.md).
