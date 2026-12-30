// The main loop of a program in the slot that is made of screens, like the firmware.
// The program defines screenRegistry (screens/registry.h): its first entry is the screen
// that it starts with, usually a RomListScreen, and the others are screens that the
// first one opens. Leaving the first one leads back to the home screen of the firmware.

#include <stdlib.h>

#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "pico/rand.h"
#include "pico/stdlib.h"

#include "drivers/audio.h"
#include "drivers/battery.h"
#include "drivers/display.h"
#include "drivers/keyboard.h"
#include "drivers/program.h"
#include "drivers/saveflash.h"
#include "engine/applink.h"
#include "engine/batteryicon.h"
#include "engine/common.h"
#include "engine/romstore.h"
#include "engine/savedata.h"
#include "engine/sound.h"
#include "engine/theme.h"
#include "screens/registry.h"

// Frame time of the Game Boy, 59.7 frames per second. Emulators run one of their frames
// per loop, so this also sets their speed.
#define FRAME_TIME_US 16742

extern char __flash_binary_end;

static Screen *screen;
static bool shouldSwitchScreen;
static uint8_t newScreenId, newOption;

static void highScoreHandler(uint32_t highscore) {
    saveHighScore(screen->screenId, highscore);
}

static void backHandler(int8_t menu, uint8_t option) {
    newScreenId = menu;
    newOption = option;
    shouldSwitchScreen = true;
}

static Screen *createScreen(int8_t index, uint8_t option) {
    return screenRegistry[index].create(backHandler, highScoreHandler, getHighScore(screenRegistry[index].id), option);
}

static void checkScreenSwitch() {
    if(!shouldSwitchScreen)
        return;
    shouldSwitchScreen = false;

    // A screen passes its own id to leave it. Built-in games go back to the list, the
    // first screen, and leaving that goes back to the firmware.
    int8_t index = findScreen(newScreenId);
    bool isOpened = newScreenId != screen->screenId && index >= 0 && screenRegistry[index].create != NULL;
    if(newScreenId == screen->screenId && index >= homeScreenCount) {
        index = 0;
        newOption = 1;
        isOpened = true;
    }
    // Delete the old screen first, as there may not be enough memory for both. That
    // also finishes the save of a game.
    delete screen;
    screen = NULL;
    if(!isOpened)
        returnToFirmware();
    screen = createScreen(index, newOption);
}

int main() {
    const uint32_t note = readProgramNote();

    sleep_ms(50);
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    sleep_ms(1);
    set_sys_clock_khz(266 * 1000, true);
    sleep_ms(50);

    srand(get_rand_32());
    loadSaveData();
    setVolume(getSettings().volume);
    setMusicEnabled(getSettings().music);
    initAudio();
    // The games that the program copies go behind its code in the slot
    RomCopy::useAreaAfter((uintptr_t)&__flash_binary_end - (uintptr_t)getRomAddress());

    Display *display = new Display();
    display->initDMAChannel();
    display->initSequence();
    display->clear(THEME_BACKGROUND);
    display->update();

    Battery &battery = Battery::instance();
    KeyBoard *keyboard = new KeyBoard();
    // Start on the home screen of the firmware goes on with the last game, if it was one
    // of this program
    const int8_t last = findScreen(getSettings().lastGame);
    if(note == APP_CONTINUE && last >= 0 && screenRegistry[last].create != NULL)
        screen = createScreen(last, getSettings().lastOption);
    else
        screen = createScreen(0, 1);

    timetype lastUpdate = getTime();
    uint32_t nextFrame = time_us_32();
    while (true) {
        uint16_t deltaTimeMS = getTimeDiffMS(lastUpdate);
        lastUpdate = getTime();

        screen->update(deltaTimeMS);
        keyboard->checkKeyState(screen);
        screen->draw(display);

        battery.sample();
        if(!screen->isFullScreen())
            drawBatteryIcon(display);
        display->update();
        checkScreenSwitch();

        // Wait for the next frame. Make up for a slightly late frame, but not for more.
        nextFrame += FRAME_TIME_US;
        int32_t wait = nextFrame - time_us_32();
        if(wait > 0)
            sleep_us(wait);
        else if(wait < -FRAME_TIME_US)
            nextFrame = time_us_32();
    }
}
