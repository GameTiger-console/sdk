# GameTiger SDK

The engine of the [GameTiger](https://github.com/codetiger/GameTiger) console, which the firmware and the programs on the card share: the board, the display, keys, sound, battery, flash and saves, the driver for the microSD card, the fonts and look of the menus, the list of games from the card, and how a program and the firmware start each other. The firmware and the programs have it as the submodule `sdk`, each at the version it was tested with: [Python](https://github.com/GameTiger-console/micropython), [Game Boy](https://github.com/GameTiger-console/gb-emu), [NES](https://github.com/GameTiger-console/nes-emu), the [media player](https://github.com/GameTiger-console/media), [Doom](https://github.com/GameTiger-console/doom) and the [PC emulator](https://github.com/GameTiger-console/x86).

It is not the [Pico SDK](https://github.com/raspberrypi/pico-sdk), which all of them need as well.

| Path | What it is |
|---|---|
| `gametiger.cmake` | Adds the engine to a build, see below. It also sets the board and the parts of the flash. |
| `boards/gametiger_rp2040.h` | The board for the Pico SDK: `PICO_BOARD=gametiger_rp2040`, with this folder in `PICO_BOARD_HEADER_DIRS` |
| `src/board_config.h` | The pins of the display, keys, speaker, card and battery |
| `src/drivers` | Display (with pictures of emulators scaled by the PIO), keys, sound, battery, flash, the card, and the start of programs (`program.h`) |
| `src/engine/applink.h` | How the firmware and a program in the slot for games start each other, and the format of a `.tiger` file: its header and its entry on the home screen |
| `src/engine/screen.h` | A screen, which the main loop updates and draws 59.7 times a second. `ScreenEnum` also numbers the saved high scores. |
| `src/engine/appmain.cpp` | The main loop of a program made of screens, with its `screenRegistry` (`src/screens/registry.h`) |
| `src/screens/romlistscreen.*`, `src/screens/cardgame.h` | The list of games of one kind on the card, which copies the chosen one into the flash (`src/engine/romstore.*`) and runs it |
| `src/engine/savedata.*` | Settings and high scores, at the end of the flash |
| `src/engine/cardsave.*`, `gamesave.*`, `batterysave.*` | Saves of games on the card, or in the flash if the card fails |
| `src/engine/font.*`, `text.*`, `theme.*`, `assets/generated` | Fonts, colors and the parts of menus, such as titles, panels and key hints. `tools/font.py` makes `fonts.h` from `assets/fonts`. |
| `src/engine/framebuffer.*`, `image.*` | Drawing |
| `src/engine/storage.*`, `third_party/fatfs` | Files on the card, with FatFs |
| `linker/pico_flash_region.ld` | Links a program to the slot for games, at 0x10200000 |
| `tools/pack.py` | Makes the `.tiger` file from the binary of a program and its `app.json` |
| `tools/icons.py` | Makes the icons of the list of a program, `listSprite` |
| `tools/objmodel.py` | Helper for writing 3D voxel icon/logo models as `.obj` and `.mtl` files |
| `tools/render_models.py` | Renders `.obj` voxel models as pixel-art PNG icons with Blender |
| `tools/memory.sh` | Checks the free heap of a program |
| `tests` | Tests on a computer, and in `tests/host` the replacements of drivers and the Pico SDK that the tests of the programs use too |

## Using it

Add it as a submodule:

```sh
git submodule add https://github.com/GameTiger-console/sdk.git sdk
```

A program made of screens, like the Game Boy emulator, uses all of it:

```cmake
include(${CMAKE_CURRENT_LIST_DIR}/sdk/gametiger.cmake)   # Before the Pico SDK, as it sets the board
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(program LANGUAGES C CXX ASM)
pico_sdk_init()
add_executable(program src/registry.cpp src/icons.cpp ...)
target_include_directories(program PRIVATE src assets)
gametiger_app(program)
```

The program defines `screenRegistry`, whose first entry is the screen it starts with, usually a `RomListScreen` for a `CardGameKind`, and `listSprite`, the icons of its list, by including the header that `tools/icons.py` writes. Leaving the first screen goes back to the firmware. The games that the list copies go into the flash behind the program. When the player presses Start on the home screen to go on with the last game, the program starts the screen in `lastGame` of the settings.

A program with its own main loop, like Doom or the PC emulator, can use parts of it instead:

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
| `keys` | Shown before the program starts, up to 207 bytes in all. Without them, the program starts at once, as it shows its own. |

```sh
python3 sdk/tools/pack.py build/program.bin build/program.tiger app.json [data file and its address]...
```

`pack.py` needs Pillow and NumPy (`pip install pillow numpy`, or `apt install python3-pil python3-numpy`). Players copy the file to the folder `apps` on the card, and it appears on the home screen.

The [Developer Guide](https://github.com/codetiger/GameTiger/blob/main/docs/dev_guide.md#separate-programs) of GameTiger describes how the firmware starts a program, and which parts of the flash it may use.

## Changing it

A change here reaches the firmware and the programs only when they move their submodule to it. Run `tests/run.sh` here, commit and push, then update the submodule in each of them, and build and test them there: their tests cover this code too. `src/engine/applink.h` is the agreement between the firmware and the programs, so raise `APP_VERSION` when it changes in a way that older programs do not follow. The firmware shows files with another version on the home screen, but does not start them. Version 2 added the name and the icons; version 3 requires programs to respect `appSlotEnd` for firmware bundles in flash (`AppBundle`).

All of them read and write the same settings and high scores, so only add fields at the end of `Settings`, and numbers at the end of `ScreenEnum`.

`tools/font.py` needs Pillow. Run it after changing the fonts, and commit `assets/generated/fonts.h`. The older font `assets/generated/alphanumfont.h` has no generator and is maintained by hand.

Only the RP2040 of the V3 board is supported so far.

## License

MIT, see [LICENSE](LICENSE). FatFs and the fonts keep their own licenses, see [THIRD_PARTY.md](THIRD_PARTY.md).
