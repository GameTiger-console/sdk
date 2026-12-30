#ifndef _GAME_TIGER_APPLINK_H
#define _GAME_TIGER_APPLINK_H

// How the firmware and a separate program in the slot for games work together. Also
// included by these programs, which can be written in C.

#include <stdint.h>

// The slot, at ROM_AREA_OFFSET in saveflash.cpp. A program is linked to this address.
#define APP_ADDRESS 0x10200000u
// Programs can keep their saves here. Neither the firmware nor other games use this
// part of the flash.
#define APP_SAVE_START 0x101c0000u
#define APP_SAVE_END 0x10200000u
// Where the slot ends, unless the firmware brings programs of its own behind it, see
// AppBundle. The last 64 KB block of the slot belongs to the firmware.
#define APP_SLOT_END 0x106e0000u

// A .tiger file has three parts: this header, the program behind it, and an AppInfo
// for the menu. The firmware copies the first two to the slot, so the header is in the
// first 256 bytes of the slot, in place of the boot stage of the Pico SDK. The vector
// table follows it. tools/pack.py makes these files.
#define APP_HEADER_SIZE 256
#define APP_MAGIC 0x50414754u // "TGAP"
#define APP_VERSION 3 // Of this file. The firmware only starts programs with the same one. 3: they keep to appSlotEnd.
#define APP_NAME_SIZE 24
#define APP_KEYS_SIZE 208

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t address; // Always APP_ADDRESS
    uint32_t size; // Of what is copied to the slot, with this header
    uint32_t checksum; // CRC-32 of what is copied, after this header
    uint32_t infoSize; // Of the AppInfo, which follows what is copied
    char name[APP_NAME_SIZE]; // On the menu, with a zero at the end
    char keys[APP_KEYS_SIZE]; // What they do, shown before the start: "A\tShoot\nB\tOpen", with a zero at the end
} AppHeader;

// The entry on the menu. The firmware reads it from the card, so it is not in the slot.
#define APP_INFO_MAGIC 0x4e4f4349u // "ICON"
#define APP_TEXT_SIZE 40
#define APP_ICON_SIZE 48 // In pixels, for each side
#define APP_LARGE_ICON_SIZE 96 // Of the selected entry

typedef struct {
    uint32_t magic;
    uint32_t accent; // 0xRRGGBB, the color of the rings behind the icon
    char text[APP_TEXT_SIZE]; // Below the name, with a zero at the end
    // The colors of both icons, as in engine/color.h, which has red in the lowest bits.
    uint16_t palette[256];
    uint8_t alphas[256]; // Of each color, 0 is transparent
    uint8_t icon[APP_ICON_SIZE * APP_ICON_SIZE]; // Each pixel is an index into the palette, row by row
    uint8_t largeIcon[APP_LARGE_ICON_SIZE * APP_LARGE_ICON_SIZE];
} AppInfo;

// A firmware can bring programs of its own in the flash, so that they need no card: a
// bundle. tools/bundle.py of the firmware puts the .tiger files into the free part of
// the firmware's area, and the rest at the end of the slot, which then ends earlier.
// This table in the last 4 KB of the firmware's area lists them. The usual build of the
// firmware writes an empty one.
#define APP_BUNDLE_ADDRESS 0x1017f000u
#define APP_BUNDLE_MAGIC 0x444e4254u // "TBND"
#define APP_BUNDLE_MAX 16

typedef struct {
    uint32_t address; // Of a .tiger file in the flash, the same as on the card
    uint32_t size; // Of the whole file
} AppBundleEntry;

typedef struct AppBundle {
    uint32_t magic;
    uint32_t count;
    uint32_t slotEnd; // At a block of 64 KB, or APP_SLOT_END
    uint32_t reserved;
    AppBundleEntry apps[APP_BUNDLE_MAX];
} AppBundle;

// Where the slot ends. A program must not write to the flash from there on, nor to the
// last block in front of it, which says for the firmware what is in the slot. On the
// console, bundle is (const AppBundle *)APP_BUNDLE_ADDRESS.
static inline uint32_t appSlotEnd(const AppBundle *bundle) {
    if(bundle->magic != APP_BUNDLE_MAGIC || bundle->slotEnd % 0x10000 != 0 || bundle->slotEnd <= APP_ADDRESS || bundle->slotEnd > APP_SLOT_END)
        return APP_SLOT_END;
    return bundle->slotEnd;
}

// The firmware and the program start each other with a restart of the chip. A note in
// the scratch register 0 of the watchdog says why, and register 1 has a value for it.
// Register 2 is 0 from the firmware, or APP_CONTINUE when the player pressed Start on
// the home screen to go on with the last game. A program can use it to tell itself
// something when it starts itself again.
// They do not survive a power cycle, which therefore always leads to the menu.
// A program can also start itself again with APP_NOTE_START.
#define APP_NOTE_START 0x47545354u // Start the program in the slot. The value is the volume, 0 to 256.
#define APP_NOTE_RETURNED 0x47545245u // It has ended
#define APP_CONTINUE 1u // In register 2: start the game that was played last

#endif
