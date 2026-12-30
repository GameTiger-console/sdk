#include "engine/romstore.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <algorithm>
#include <memory>
#include <string_view>

#include "drivers/saveflash.h"
#include "engine/applink.h"
#include "engine/cardsave.h"
#include "engine/crc32.h"
#include "engine/font.h"

// The last sector of the area says which game is in it. It is erased first and
// written last, so a game that was only partly copied is never used.
struct RomHeader {
    uint32_t magic;
    uint32_t fileId;
    uint32_t size;
    uint32_t checksum; // Of the fields before it
};
#define ROM_HEADER_MAGIC 0x4d4f5247 // "GROM"
#define SECTORS_PER_BLOCK (ROM_BLOCK_SIZE / SAVE_SECTOR_SIZE)
#define SECTORS_PER_STEP 4

// The firmware uses the whole slot, see useArea: -1 is its last block.
static int romFirstBlock = 0, romHeaderBlock = -1;
#define HEADER_SECTOR (headerBlock() * SECTORS_PER_BLOCK + SECTORS_PER_BLOCK - 1)
#define MAX_ROM_SIZE ((uint32_t)(headerBlock() - romFirstBlock) * ROM_BLOCK_SIZE)

int RomCopy::getSlotBlocks() {
    static_assert(APP_SLOT_END - APP_ADDRESS == ROM_AREA_SIZE);
    return (appSlotEnd(readAppBundle()) - APP_ADDRESS) / ROM_BLOCK_SIZE;
}

static int headerBlock() {
    return romHeaderBlock >= 0 ? romHeaderBlock : RomCopy::getSlotBlocks() - 1;
}

static uint32_t headerChecksum(const RomHeader &header) {
    return crc32((const uint8_t*)&header, offsetof(RomHeader, checksum));
}

static bool isGame(const RomFormat &format, const FILINFO &info) {
    // macOS adds a hidden file that starts with a dot for each file
    if(info.fattrib & (AM_DIR | AM_HID) || info.fname[0] == '.')
        return false;
    const char *dot = strrchr(info.fname, '.');
    for (const char *const *extension = format.extensions; dot != NULL && *extension != NULL; extension++)
        if(strcasecmp(dot, *extension) == 0)
            return true;
    return false;
}

// Leaves out what the fonts do not have, and turns brackets into spaces
static void copyText(char *dest, size_t size, std::string_view text) {
    size_t length = 0;
    while(!text.empty()) {
        const char *start = text.data();
        uint32_t character = nextCharacter(text);
        size_t bytes = text.data() - start;
        if(character >= 0x300 && character < 0x370) // Accents that follow their letter
            continue;
        if(!hasGlyph(character) || character == 0xa0 || (character < 0x80 && strchr("()[]_", character))) {
            start = " ";
            bytes = 1;
        }
        if(length + bytes >= size)
            break;
        if(*start == ' ' && (length == 0 || dest[length - 1] == ' '))
            continue;
        memcpy(dest + length, start, bytes);
        length += bytes;
    }
    while(length > 0 && dest[length - 1] == ' ')
        length--;
    dest[length] = 0;
}

static void setNames(RomEntry &entry, const char *name) {
    const char *end = strrchr(name, '.');
    const char *split = name + strcspn(name, "([");
    if(split > end)
        split = end;
    copyText(entry.title, sizeof(entry.title), std::string_view(name, split - name));
    copyText(entry.details, sizeof(entry.details), std::string_view(split, end - split));
    if(entry.title[0] == 0) // For example only Japanese letters
        snprintf(entry.title, sizeof(entry.title), "Game %d", entry.fileNumber);
}

int listRoms(const RomFormat &format, RomEntry *entries, int maxCount) {
    int count = 0;
    for (uint8_t i = 0; format.folders[i] != NULL; i++) {
        DIR folder;
        FILINFO info;
        if(f_opendir(&folder, format.folders[i]) != FR_OK)
            continue;
        for (uint16_t number = 0; f_readdir(&folder, &info) == FR_OK && info.fname[0] != 0; number++) {
            if(!isGame(format, info))
                continue;
            if(entries != NULL && count < maxCount) {
                RomEntry &entry = entries[count];
                entry.fileNumber = number;
                entry.folder = i;
                setNames(entry, info.fname);
            }
            count++;
        }
        f_closedir(&folder);
    }
    return count;
}

#define GAME_PATH_SIZE (sizeof(FILINFO::fname) + 12)

static bool openGame(const RomFormat &format, const RomEntry &entry, FIL &file, FILINFO &info, char *path) {
    DIR folder;
    if(f_opendir(&folder, format.folders[entry.folder]) != FR_OK)
        return false;
    for (int i = 0; i <= entry.fileNumber; i++)
        if(f_readdir(&folder, &info) != FR_OK || info.fname[0] == 0)
            return false;
    f_closedir(&folder);
    snprintf(path, GAME_PATH_SIZE, "%s/%s", format.folders[entry.folder], info.fname);
    return isGame(format, info) && f_open(&file, path, FA_READ) == FR_OK;
}

int readLevels(const RomFormat &format, const RomEntry &entry, char *text, int size, int maxCount) {
    if(format.levelMark == NULL)
        return 0;
    // Too much for the stack
    struct Work {
        FIL file;
        FILINFO info;
        char path[GAME_PATH_SIZE];
        char start[513];
    };
    std::unique_ptr<Work> work(new Work);
    UINT length = 0;
    if(!openGame(format, entry, work->file, work->info, work->path))
        return 0;
    if(f_read(&work->file, work->start, sizeof(work->start) - 1, &length) != FR_OK)
        length = 0;
    f_close(&work->file);
    work->start[length] = 0;

    const char *line = work->start;
    if(strncmp(line, "\xef\xbb\xbf", 3) == 0) // Some editors on Windows put this in front
        line += 3;
    const size_t markLength = strlen(format.levelMark);
    while(strncasecmp(line, format.levelMark, markLength) != 0) {
        line = strchr(line, '\n');
        if(line == NULL)
            return 0;
        line++;
    }
    std::string_view names(line + markLength, strcspn(line + markLength, "\r\n"));
    int count = 0;
    while(!names.empty() && count < maxCount && size > 1) {
        const size_t end = std::min(names.find(','), names.size());
        copyText(text, size, names.substr(0, end));
        names.remove_prefix(std::min(end + 1, names.size()));
        const int used = strlen(text) + 1;
        if(used == 1) // Nothing between two commas
            continue;
        text += used;
        size -= used;
        count++;
    }
    return count;
}

// Opens the file and finds out if it is a game that fits
RomCopy::Status RomCopy::check(const RomEntry &entry) {
    FILINFO info;
    char path[GAME_PATH_SIZE];
    if(!openGame(this->format, entry, this->file, info, path))
        return READ_ERROR;
    this->isOpen = true;
    snprintf(this->savePath, sizeof(this->savePath), "%s/%.*s%s", CARD_SAVE_FOLDER, (int)(strrchr(info.fname, '.') - info.fname), info.fname, this->format.saveExtension);

    // The file system does not notice when a file is replaced, but its date changes
    uint32_t id[] = {crc32((const uint8_t*)path, strlen(path)), (uint32_t)info.fsize, info.fdate, info.ftime};
    this->fileId = crc32((const uint8_t*)id, sizeof(id));

    Status status = this->format.check(this->file, this->size);
    if(status != COPYING)
        return status;
    if(f_lseek(&this->file, 0) != FR_OK)
        return READ_ERROR;
    if(this->size > MAX_ROM_SIZE)
        return TOO_LARGE;
    return info.fsize < this->size ? INCOMPLETE : COPYING;
}

RomCopy::Status RomCopy::open(const RomEntry &entry) {
    this->close();
    this->size = this->done = 0;
    Status status = this->check(entry);
    if(status != COPYING) {
        this->close();
        return status;
    }
    return this->startCopy();
}

RomCopy::Status RomCopy::startCopy() {
    RomHeader header;
    memcpy(&header, readRomFlash(HEADER_SECTOR), sizeof(header));
    if(header.magic == ROM_HEADER_MAGIC && header.checksum == headerChecksum(header) && header.fileId == this->fileId && header.size == this->size) {
        this->close();
        return READY;
    }
    eraseRomBlock(headerBlock());
    // A program keeps the header of its games in the block in front of it. The new
    // program could overwrite these games, so they are gone for it.
    if(romFirstBlock == 0 && headerBlock() > 1)
        eraseRomBlock(headerBlock() - 1);
    return COPYING;
}

RomCopy::Status RomCopy::openFlash(const uint8_t *data, uint32_t size, uint32_t id) {
    this->close();
    this->done = 0;
    this->size = size;
    this->fileId = id;
    this->savePath[0] = 0;
    if(size > MAX_ROM_SIZE)
        return TOO_LARGE;
    this->source = data;
    this->isOpen = true;
    return this->startCopy();
}

RomCopy::Status RomCopy::openFile(const RomFormat &format, const RomEntry &entry, FIL &file) {
    FILINFO info;
    char path[GAME_PATH_SIZE];
    if(!openGame(format, entry, file, info, path))
        return READ_ERROR;
    uint32_t size = 0;
    Status status = format.check(file, size);
    if(status == COPYING)
        status = info.fsize < size ? INCOMPLETE : READY;
    if(status != READY)
        f_close(&file);
    return status;
}

RomCopy::Status RomCopy::copyPart() {
    static_assert(SAVE_SECTOR_SIZE * SECTORS_PER_STEP <= ROM_BLOCK_SIZE);
    uint8_t *buffer = new uint8_t[SAVE_SECTOR_SIZE];
    Status status = COPYING;
    for (int i = 0; i < SECTORS_PER_STEP && status == COPYING; i++) {
        int sector = romFirstBlock * SECTORS_PER_BLOCK + this->done / SAVE_SECTOR_SIZE;
        UINT length;
        const uint32_t left = this->size - this->done, part = left < SAVE_SECTOR_SIZE ? left : SAVE_SECTOR_SIZE;
        // From the flash too through the buffer, as nothing may read the flash while it is written
        if(this->source != NULL)
            memcpy(buffer, this->source + this->done, part);
        if(this->source == NULL && (f_read(&this->file, buffer, part, &length) != FR_OK || length != part))
            status = READ_ERROR;
        else {
            memset(buffer + part, 0xff, SAVE_SECTOR_SIZE - part);
            writeRomSector(sector, buffer);
            if(memcmp(readRomFlash(sector), buffer, SAVE_SECTOR_SIZE) != 0)
                status = FLASH_ERROR;
            else
                this->done += part;
        }
        if(this->done == this->size)
            break;
    }
    if(status == COPYING && this->done == this->size) {
        memset(buffer, 0xff, SAVE_SECTOR_SIZE);
        RomHeader header = {ROM_HEADER_MAGIC, this->fileId, this->size, 0};
        header.checksum = headerChecksum(header);
        memcpy(buffer, &header, sizeof(header));
        writeRomSector(HEADER_SECTOR, buffer);
        status = memcmp(readRomFlash(HEADER_SECTOR), buffer, SAVE_SECTOR_SIZE) == 0 ? READY : FLASH_ERROR;
    }
    delete[] buffer;
    return status;
}

RomCopy::Status RomCopy::step() {
    if(!this->isOpen)
        return READ_ERROR;
    if(this->done % ROM_BLOCK_SIZE == 0)
        eraseRomBlock(romFirstBlock + this->done / ROM_BLOCK_SIZE);
    Status status = this->copyPart();
    if(status != COPYING) {
        printf("[RomStore] Copied %lu bytes: %d\n", (unsigned long)this->done, status);
        this->close();
    }
    return status;
}

void RomCopy::close() {
    if(this->isOpen && this->source == NULL)
        f_close(&this->file);
    this->isOpen = false;
    this->source = NULL;
}

const uint8_t *RomCopy::getRom() {
    return getRomAddress() + romFirstBlock * ROM_BLOCK_SIZE;
}

uint32_t RomCopy::getRomSize() {
    RomHeader header;
    memcpy(&header, readRomFlash(HEADER_SECTOR), sizeof(header));
    return header.size;
}

void RomCopy::useArea(int first, int header) {
    romFirstBlock = first;
    romHeaderBlock = header;
}

void RomCopy::useAreaAfter(uint32_t programSize) {
    const int first = (programSize + ROM_BLOCK_SIZE - 1) / ROM_BLOCK_SIZE;
    const int lastBlock = getSlotBlocks() - 1;
    useArea(first, first < lastBlock - 1 ? lastBlock - 1 : first);
}
