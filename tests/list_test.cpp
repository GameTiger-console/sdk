// Runs the list of games on the microSD card on a computer, with a simulated card and
// flash, and a kind of game that needs no emulator. The programs test their own kinds.

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

// The test looks at the inside of the screens
#define private public
#define protected public
#include "engine/assets.cpp"
#include "engine/cardsave.cpp"
#include "engine/font.cpp"
#include "engine/framebuffer.cpp"
#include "engine/gamesave.cpp"
#include "engine/image.cpp"
#include "engine/romstore.cpp"
#include "engine/sound.cpp"
#include "engine/text.cpp"
#include "engine/theme.cpp"
#include "screens/romlistscreen.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#include "gameflash.h"
#include "simcard.h"
#include "testsettings.h"
#include "testregistry.h"

// Replaces engine/common.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
size_t getFreeMemory() { return 64 * 1024; }
uint32_t time_us_32() { return 0; }

// The icons of the list, which a program makes with tools/icons.py
Image listSprite = alphanumfont;

#define CARD_SECTORS (64 * 2048)
#define LAST_BLOCK (ROM_AREA_SIZE / ROM_BLOCK_SIZE - 1)

static Display display;
static int exits;
static std::string folder;

static void onReturn(int8_t, uint8_t option) {
    CHECK(option == 1);
    exits++;
}

static void writeFile(const char *path, const std::vector<uint8_t> &data) {
    FIL file;
    UINT size;
    CHECK(f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
    CHECK(f_write(&file, data.data(), data.size(), &size) == FR_OK && size == data.size());
    CHECK(f_close(&file) == FR_OK);
}

static void formatCard(uint32_t sectors = CARD_SECTORS) {
    static uint8_t work[4096];
    MKFS_PARM format = {FM_FAT | FM_FAT32, 0, 0, 0, 0};
    card.insert(CARD_LARGE, sectors);
    CHECK(openStorage() == STORAGE_UNKNOWN_FORMAT);
    CHECK(f_mkfs("", &format, work, sizeof(work)) == FR_OK && openStorage() == STORAGE_READY);
}

static void show(RomListScreen &screen, const char *name) {
    screen.draw(&display);
    if(!folder.empty())
        display.save((folder + "/list-" + name + ".ppm").c_str());
}

static bool shows(RomListScreen &screen, const char *message) {
    screen.draw(&display);
    return screen.state == RomListScreen::MESSAGE && strcmp(screen.message, message) == 0;
}

static void press(RomListScreen &screen, uint8_t key) {
    screen.keyPressed(key);
    screen.keyReleased(key);
    screen.draw(&display);
}

static void select(RomListScreen &screen, const char *title) {
    CHECK(screen.state == RomListScreen::LIST);
    for (int i = 0; i < screen.count; i++)
        if(strcmp(screen.entries[i].title, title) == 0) {
            screen.selected = i;
            return;
        }
    CHECK(!"title is in the list");
}

// Returns how many steps the copy took
static int waitForCopy(RomListScreen &screen) {
    int steps = 0;
    for (; screen.state == RomListScreen::COPYING; steps++) {
        screen.update(17);
        screen.draw(&display);
    }
    return steps;
}

// A kind of game whose files can have any size. The first byte is its letter, and the
// rest is copied without checks.
class OtherGame : public CardGame {
public:
    const uint8_t *rom;
    std::string savePath;

    OtherGame(ScreenEnum id, ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, const char *savePath)
        : CardGame(id, rcb, hscb, option), rom(rom), savePath(savePath) {}
    bool finishSave() override { return true; }
    void update(uint16_t) override {}
    void draw(Display *) override {}
    void keyPressed(uint8_t key) override { this->returnCallBack(this->screenId, this->option); }
};

template <char LETTER>
static RomCopy::Status checkOther(FIL &file, uint32_t &size) {
    char first;
    UINT length;
    if(f_read(&file, &first, 1, &length) != FR_OK)
        return RomCopy::READ_ERROR;
    size = f_size(&file);
    return length == 1 && first == LETTER ? RomCopy::COPYING : RomCopy::NOT_A_GAME;
}

template <char LETTER, ScreenEnum ID>
static CardGame *createOther(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, uint32_t size, const char *savePath) {
    CHECK(size > 0 && rom[0] == LETTER && size == RomCopy::getRomSize() && rom == RomCopy::getRom());
    return new OtherGame(ID, rcb, hscb, option, rom, savePath);
}

static const char *const otherFolders[] = {"/roms", NULL};
static const char *const xyzExtensions[] = {".xyz", NULL};
static const char *const abcExtensions[] = {".abc", NULL};
static const RomFormat xyzFormat = {otherFolders, xyzExtensions, ".xyz.sav", checkOther<'X'>, NULL};
static const RomFormat abcFormat = {otherFolders, abcExtensions, ".abc.sav", checkOther<'A'>, NULL};
static const CardGameKind xyzGames = {NESSCREEN, "Xyz", false, &xyzFormat, "No Xyz games in the folder roms", "This is something else", "", createOther<'X', NESSCREEN>};
static const CardGameKind abcGames = {GAMEBOYSCREEN, "Abc", false, &abcFormat, "No Abc games", "Not an Abc game", "", createOther<'A', GAMEBOYSCREEN>};

static std::vector<uint8_t> makeFile(uint32_t size, char letter) {
    std::vector<uint8_t> file(size);
    for (uint32_t i = 0; i < size; i++)
        file[i] = (i * 2654435761u + size) >> 24;
    file[0] = letter;
    return file;
}

static void testMessages() {
    exits = 0;
    card.insert(CARD_NONE, 0);
    RomListScreen screen(xyzGames, onReturn, NULL, 0, 1);
    CHECK(shows(screen, "No SD card found"));
    show(screen, "nocard");
    card.insert(CARD_LARGE, CARD_SECTORS);
    press(screen, KEY_A);
    CHECK(shows(screen, "Format the SD card as FAT32"));
    formatCard();
    press(screen, KEY_A);
    CHECK(shows(screen, "No Xyz games in the folder roms"));
    press(screen, KEY_SELECT);
    CHECK(exits == 1);
}

static void testKinds() {
    formatCard();
    CHECK(f_mkdir("/roms") == FR_OK);
    std::vector<uint8_t> abc = makeFile(70000, 'A');
    writeFile("/roms/Same.abc", abc);
    // Around the sizes in which the copy works, and the largest one
    const uint32_t sizes[] = {1, 4095, 4096, 4097, 16384, 24592, 65536, 65537, MAX_ROM_SIZE};
    std::vector<std::vector<uint8_t>> files;
    for (uint32_t size : sizes) {
        files.push_back(makeFile(size, 'X'));
        writeFile(("/roms/Size " + std::to_string(size) + ".XYZ").c_str(), files.back());
    }
    writeFile("/roms/Same.xyz", files[3]);
    writeFile("/roms/Wrong.xyz", {'Y', 1, 2});
    writeFile("/roms/Empty.xyz", {});
    writeFile("/roms/Large.xyz", std::vector<uint8_t>(MAX_ROM_SIZE + 1, 'X'));

    // Each list only has its own kind
    exits = 0;
    RomListScreen abcs(abcGames, onReturn, NULL, 0, 1), xyzs(xyzGames, onReturn, NULL, 0, 1);
    CHECK(abcs.count == 1 && xyzs.count == 13 && abcs.screenId == GAMEBOYSCREEN && xyzs.screenId == NESSCREEN);
    show(xyzs, "list");

    const char *problems[][2] = {{"Wrong", "This is something else"}, {"Empty", "This is something else"}, {"Large", "This game is too large"}};
    for (auto &problem : problems) {
        select(xyzs, problem[0]);
        press(xyzs, KEY_A);
        CHECK(shows(xyzs, problem[1]));
        press(xyzs, KEY_A);
    }
    for (size_t i = 0; i < files.size(); i++) {
        for (int again = 0; again < 2; again++) {
            select(xyzs, ("Size " + std::to_string(sizes[i])).c_str());
            press(xyzs, KEY_A);
            CHECK((waitForCopy(xyzs) > 0) == !again);
            CHECK(xyzs.state == RomListScreen::PLAYING);
            CHECK(memcmp(static_cast<OtherGame*>(xyzs.game)->rom, files[i].data(), files[i].size()) == 0);
            press(xyzs, KEY_A);
            xyzs.update(17);
            CHECK(xyzs.state == RomListScreen::LIST);
        }
    }

    // Both kinds share the slot, but not the saves of games with the same name
    for (int i = 0; i < 2; i++) {
        select(xyzs, "Same");
        press(xyzs, KEY_A);
        CHECK(waitForCopy(xyzs) > 0);
        CHECK(static_cast<OtherGame*>(xyzs.game)->savePath == "/saves/Same.xyz.sav");
        press(xyzs, KEY_A);
        xyzs.update(17);
        select(abcs, "Same");
        press(abcs, KEY_A);
        CHECK(waitForCopy(abcs) > 0 && memcmp(romFlash, abc.data(), abc.size()) == 0);
        CHECK(static_cast<OtherGame*>(abcs.game)->savePath == "/saves/Same.abc.sav");
        press(abcs, KEY_A);
        abcs.update(17);
    }
    CHECK(exits == 0);
}

// A program in the slot copies its games behind itself, and keeps the block that says
// which program is in the slot
static void testProgramArea() {
    formatCard();
    CHECK(f_mkdir("/roms") == FR_OK);
    const uint32_t programSize = 5 * ROM_BLOCK_SIZE + 100;
    std::vector<uint8_t> program(programSize, 0x5a), firmwareHeader(ROM_BLOCK_SIZE, 0xa5);
    memcpy(romFlash, program.data(), programSize);
    memcpy(romFlash + LAST_BLOCK * ROM_BLOCK_SIZE, firmwareHeader.data(), ROM_BLOCK_SIZE);
    RomCopy::useAreaAfter(programSize);
    const uint32_t largest = (LAST_BLOCK - 1 - 6) * ROM_BLOCK_SIZE;
    CHECK(MAX_ROM_SIZE == largest && RomCopy::getRom() == romFlash + 6 * ROM_BLOCK_SIZE);

    std::vector<uint8_t> game = makeFile(200000, 'X'), fits = makeFile(largest, 'X');
    writeFile("/roms/Game.xyz", game);
    writeFile("/roms/Fits.xyz", fits);
    writeFile("/roms/Large.xyz", makeFile(largest + 1, 'X'));
    RomListScreen screen(xyzGames, onReturn, NULL, 0, 1);
    select(screen, "Large");
    press(screen, KEY_A);
    CHECK(shows(screen, "This game is too large"));
    press(screen, KEY_A);
    for (const char *title : {"Game", "Fits", "Game"}) {
        select(screen, title);
        press(screen, KEY_A);
        CHECK(waitForCopy(screen) > 0 && screen.state == RomListScreen::PLAYING);
        const std::vector<uint8_t> &data = strcmp(title, "Game") == 0 ? game : fits;
        CHECK(RomCopy::getRomSize() == data.size() && memcmp(RomCopy::getRom(), data.data(), data.size()) == 0);
        press(screen, KEY_A);
        screen.update(17);
    }
    // Again without a copy
    select(screen, "Game");
    press(screen, KEY_A);
    CHECK(waitForCopy(screen) == 0 && screen.state == RomListScreen::PLAYING);
    press(screen, KEY_A);
    screen.update(17);
    CHECK(memcmp(romFlash, program.data(), programSize) == 0);
    CHECK(memcmp(romFlash + LAST_BLOCK * ROM_BLOCK_SIZE, firmwareHeader.data(), ROM_BLOCK_SIZE) == 0);
    RomCopy::useArea(0, -1);
}

static uint32_t copyAll(RomCopy &copy, RomCopy::Status status) {
    uint32_t steps = 0;
    for (; status == RomCopy::COPYING && steps < 100000; steps++)
        status = copy.step();
    CHECK(status == RomCopy::READY);
    return steps;
}

// A firmware that brings programs in the flash: the slot ends in front of them
static void testBundle() {
    const int slotBlocks = 40;
    const uint32_t slotEnd = APP_ADDRESS + slotBlocks * ROM_BLOCK_SIZE;
    for (uint32_t end : {slotEnd + 1, APP_ADDRESS, APP_SLOT_END + ROM_BLOCK_SIZE}) { // Damaged tables count as none
        appBundle = {APP_BUNDLE_MAGIC, 0, end, 0, {}};
        CHECK(RomCopy::getSlotBlocks() == ROM_AREA_SIZE / ROM_BLOCK_SIZE);
    }
    appBundle = {APP_BUNDLE_MAGIC ^ 1, 0, slotEnd, 0, {}};
    CHECK(RomCopy::getSlotBlocks() == ROM_AREA_SIZE / ROM_BLOCK_SIZE);
    appBundle = {APP_BUNDLE_MAGIC, 1, slotEnd, 0, {}};
    CHECK(RomCopy::getSlotBlocks() == slotBlocks && appSlotEnd(&appBundle) == slotEnd);

    // A program keeps its games in front of the last block
    RomCopy::useAreaAfter(3 * ROM_BLOCK_SIZE - 10);
    CHECK(MAX_ROM_SIZE == (uint32_t)(slotBlocks - 2 - 3) * ROM_BLOCK_SIZE);

    // The firmware copies a program from the flash, without touching what is behind the slot
    std::vector<uint8_t> program = makeFile(2 * ROM_BLOCK_SIZE + 5, 'P'), behind(ROM_BLOCK_SIZE, 0x77), gamesHeader(ROM_BLOCK_SIZE, 0x33);
    memcpy(firmwareFlash + 0x100000, program.data(), program.size());
    memcpy(romFlash + slotBlocks * ROM_BLOCK_SIZE, behind.data(), behind.size());
    memcpy(romFlash + (slotBlocks - 2) * ROM_BLOCK_SIZE, gamesHeader.data(), gamesHeader.size());
    RomCopy::useArea(0, -1);
    CHECK(MAX_ROM_SIZE == (uint32_t)(slotBlocks - 1) * ROM_BLOCK_SIZE);
    RomCopy copy(xyzFormat);
    CHECK(copy.openFlash(readFlash(0x10100000), slotBlocks * ROM_BLOCK_SIZE, 1) == RomCopy::TOO_LARGE);
    CHECK(copyAll(copy, copy.openFlash(readFlash(0x10100000), program.size(), 1)) > 0);
    CHECK(RomCopy::getRomSize() == program.size() && memcmp(RomCopy::getRom(), program.data(), program.size()) == 0);
    CHECK(memcmp(romFlash + slotBlocks * ROM_BLOCK_SIZE, behind.data(), behind.size()) == 0);
    // The games of the program before could be overwritten by this one
    CHECK(std::all_of(romFlash + (slotBlocks - 2) * ROM_BLOCK_SIZE, romFlash + (slotBlocks - 1) * ROM_BLOCK_SIZE, [](uint8_t value) { return value == 0xff; }));
    // Once more without copying
    CHECK(copyAll(copy, copy.openFlash(readFlash(0x10100000), program.size(), 1)) == 0);
    CHECK(copyAll(copy, copy.openFlash(readFlash(0x10100000), program.size(), 2)) > 0);

    appBundle = {};
    RomCopy::useArea(0, -1);
}

static std::vector<uint8_t> makeSave(uint32_t size, uint32_t number) {
    std::vector<uint8_t> data(size);
    for (uint32_t i = 0; i < size; i++)
        data[i] = (number * 7919 + i) * 2654435761u >> 24;
    return data;
}

static void restartCard() {
    card.type = CARD_LARGE;
    card.writesToPowerCut = -1;
    CHECK(openStorage() == STORAGE_READY);
}

// The number of the save in the file, 0 for none
static int findSave(const char *path, uint32_t size, int count) {
    std::vector<uint8_t> data(size);
    uint8_t clock[GAME_CLOCK_SIZE] = {};
    CardSaveResult result = loadCardSave(path, data.data(), size, clock);
    CHECK(result != CARD_SAVE_ERROR);
    if(result == CARD_SAVE_NONE)
        return 0;
    for (int i = 1; i <= count; i++)
        if(data == makeSave(size, i)) {
            CHECK(clock[0] == i && clock[4] == 1);
            return i;
        }
    CHECK(!"the save is damaged");
}

static bool store(const char *path, uint32_t size, uint8_t number) {
    uint8_t clock[GAME_CLOCK_SIZE] = {number, 0, 0, 0, 1};
    return storeCardSave(path, makeSave(size, number).data(), size, clock);
}

// Cuts the power after every number of written sectors. Can be split into parts that
// run at the same time.
static void testPowerCuts(int part, int parts) {
    int cuts = 0, finished = 0;
    for (uint32_t size : {8 * 1024, 32 * 1024}) {
        for (int before : {0, 1}) { // Without and with an old save
            formatCard(16 * 1024);
            CHECK(store("/saves/Other.sav", size, 9));
            if(before)
                CHECK(store("/saves/Game.sav", size, 1));
            const std::vector<uint8_t> start = card.data;
            bool done = false;
            for (int writes = part; !done; writes += parts) {
                card.data = start;
                restartCard();
                card.writesToPowerCut = writes;
                done = store("/saves/Game.sav", size, 2);
                if(!done) {
                    CHECK(card.type == CARD_NONE);
                    cuts++;
                }
                restartCard();
                // The power also fails while the save is finished
                if(writes % 3 > 0) {
                    card.writesToPowerCut = writes * 7 % 40;
                    finishCardSave();
                    restartCard();
                }
                CHECK(finishCardSave());
                int found = findSave("/saves/Game.sav", size, 2);
                CHECK(done ? found == 2 : found == 2 || found == before);
                finished += !done && found == 2;
                CHECK(findSave("/saves/Other.sav", size, 9) == 9);
                CHECK(store("/saves/Game.sav", size, 3) && store("/saves/Other.sav", size, 4));
                CHECK(findSave("/saves/Game.sav", size, 3) == 3 && findSave("/saves/Other.sav", size, 4) == 4);
            }
        }
    }
    CHECK(cuts > 200 / parts && finished > 100 / parts);
}

static void testUnfinishedSave() {
    // An unfinished save of one game is not lost when another one saves
    formatCard();
    CHECK(store("/saves/Game.sav", 8192, 1));
    card.writesToPowerCut = 25;
    CHECK(!store("/saves/Game.sav", 8192, 2));
    restartCard();
    CHECK(!store("/saves/Other.sav", 8192, 3));
    CHECK(finishCardSave() && findSave("/saves/Game.sav", 8192, 2) == 2 && store("/saves/Other.sav", 8192, 3));
}

// Usage: list_test [folder for screenshots], or list_test --power-cuts part parts
int main(int argc, char **argv) {
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    if(argc == 4 && strcmp(argv[1], "--power-cuts") == 0) {
        testPowerCuts(atoi(argv[2]), atoi(argv[3]));
        fprintf(stderr, "Saves on the SD card, part %s passed\n", argv[2]);
        return 0;
    }
    folder = argc > 1 ? argv[1] : "";
    testMessages();
    testKinds();
    testProgramArea();
    testBundle();
    testUnfinishedSave();
    fprintf(stderr, "Game list passed\n");
    return 0;
}
