// Draws on the frame buffer with the fonts of the SDK, and checks the pixels

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <string_view>
#include <vector>

#include "drivers/display.h"
#include "engine/font.h"
#include "engine/text.h"
#include "engine/theme.h"

#define CHECK(condition) \
    do { if(!(condition)) { printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

// Replaces engine/common.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
size_t getFreeMemory() { return 64 * 1024; }

static Display display;

static int countPixels(Color color) {
    int count = 0;
    for (int y = 0; y < DISPLAY_HEIGHT; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++)
            count += display.getPixel(x, y).value == color.value;
    return count;
}

static void testFrameBuffer() {
    // An outline lies inside of its area, also at the edges of the screen
    const Rect2 areas[] = {Rect2(0, 0, 16, 16), Rect2(304, 224, 16, 16), Rect2(100, 50, 40, 10), Rect2(5, 5, 1, 1)};
    for (const Rect2 &area : areas) {
        display.clear(BLACKCOLOR);
        display.rect(area, WHITECOLOR);
        int right = area.x + area.w - 1, bottom = area.y + area.h - 1;
        for (int y = 0; y < DISPLAY_HEIGHT; y++)
            for (int x = 0; x < DISPLAY_WIDTH; x++) {
                bool inside = x >= area.x && x <= right && y >= area.y && y <= bottom;
                bool edge = x == area.x || x == right || y == area.y || y == bottom;
                CHECK(display.getPixel(x, y).value == (inside && edge ? 0xffff : 0));
            }
    }
    display.clear(BLACKCOLOR);
    display.rect(Rect2(5, 5, 0, 10), WHITECOLOR);
    CHECK(countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT);

    // Areas are cut off at each side of the screen
    struct { Rect2 area; int pixels; } cuts[] = {
        {Rect2(-10, 20, 30, 5), 20 * 5}, {Rect2(310, 20, 30, 5), 10 * 5}, {Rect2(20, -3, 5, 10), 5 * 7},
        {Rect2(20, 235, 50, 10), 50 * 5}, {Rect2(-20, 0, 20, 10), 0}, {Rect2(320, 0, 20, 10), 0},
        {Rect2(-5, -5, 400, 300), DISPLAY_WIDTH * DISPLAY_HEIGHT},
    };
    for (auto &cut : cuts)
        for (int alpha : {255, 128}) {
            display.clear(BLACKCOLOR);
            display.fillRect(cut.area, WHITECOLOR, alpha);
            CHECK(countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT - cut.pixels);
        }
    for (Vec2 pos : {Vec2(-1, 0), Vec2(320, 0), Vec2(0, -1), Vec2(0, 240)})
        display.setPixel(pos, WHITECOLOR);
}

static void testPicture() {
    // A picture of 144 lines fills the height, and the rest of the memory is free
    display.clear(REDCOLOR);
    size_t freeSize;
    uint8_t *memory = display.startPicture(GAME_BOY_PICTURE, &freeSize);
    CHECK((uintptr_t)memory % 8 == 0 && freeSize >= 102 * 1024);
    CHECK(countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT);
    memset(memory, 0xa5, freeSize);
    for (int line = 0; line < 144; line++)
        for (int column = 0; column < 160; column++)
            display.getLine(line)[column] = Color((uint16_t)((line + 1) << 8 | column));

    // Drawing is cut off at the edges of the corner
    display.fillRect(Rect2(-10, -10, 400, 300), REDCOLOR);
    display.fillRect(Rect2(-10, -10, 400, 300), WHITECOLOR, 128);
    display.clear(GREENCOLOR);
    for (int y = -5; y < DISPLAY_HEIGHT + 5; y++)
        for (int x = -5; x < DISPLAY_WIDTH + 5; x++)
            display.setPixel(Vec2(x, y), GREENCOLOR);
    drawText(&display, "WWWWWWWW", DISPLAY_WIDTH - 60, 14);
    drawText(&display, "WWWWWWWW", 200, -5);
    display.fillRect(Rect2(-10, -10, 400, 300), GREENCOLOR);
    for (size_t i = 0; i < freeSize; i++)
        CHECK(memory[i] == 0xa5);
    for (int y = 0; y < DISPLAY_HEIGHT; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            uint16_t expected = x < 13 || x >= 280 ? 0 : y * 144 / 240 + 1;
            // The first line that ends below the row
            if(expected != 0)
                for (expected = 1; expected * 240 / 144 <= y; expected++);
            // Five columns show three pixels, and the first one is two columns wide
            if(expected != 0)
                expected = expected << 8 | ((x - 13) * 3 + 1) / 5;
            if(x >= 280 && y < 24)
                expected = GREENCOLOR.value;
            CHECK(display.getPixel(x, y).value == expected);
        }
    display.endPicture();
    CHECK(countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT);

    // The icon next to the picture keeps its place
    drawText(&display, "USB", DISPLAY_WIDTH - 8, 6, Align::RIGHT);
    int textPixels = DISPLAY_WIDTH * DISPLAY_HEIGHT - countPixels(BLACKCOLOR);
    display.startPicture(GAME_BOY_PICTURE, &freeSize);
    drawText(&display, "USB", DISPLAY_WIDTH - 8, 6, Align::RIGHT);
    CHECK(textPixels > 0 && countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT - textPixels);
    display.endPicture();
}

static void testFonts(const char *folder) {
    // Wrong or incomplete UTF-8 never reads past the end
    for (const char *text : {"\xc3", "\xe2\x80", "\xf0\x9f\x90", "\x80", "\xff", "\xc3" "a"}) {
        std::string copy(text);
        std::vector<char> exact(copy.begin(), copy.end());
        std::string_view view(exact.data(), exact.size());
        CHECK(nextCharacter(view) == 0xfffd);
    }
    std::string_view text = "\u00e9\u2026a";
    CHECK(nextCharacter(text) == 0xe9 && nextCharacter(text) == 0x2026 && nextCharacter(text) == 'a' && text.empty());
    CHECK(hasGlyph(0xe9) && hasGlyph(0x20ac) && !hasGlyph(0x3042) && !hasGlyph(0x7f));

    for (const Font *font : {&smallFont, &normalFont, &largeFont, &pixelFont}) {
        CHECK(getTextWidth(*font, "\u3042") == getTextWidth(*font, "?"));
        CHECK(getTextWidth(*font, "Tiger", 3) == 3 * getTextWidth(*font, "Tiger"));
        const int width = getTextWidth(*font, "Tig");
        CHECK(getFittingLength(*font, "Tiger", width) == 3 && getFittingLength(*font, "Tiger", width - 1) == 2);
        CHECK(getFittingLength(*font, "Tiger", 0) == 0);
        // Letters stay inside of their line, and texts next to each other do not overlap much
        for (int c = 0x20; c < 0x7f; c++) {
            const Glyph &glyph = font->glyphs[c - 0x20];
            CHECK(glyph.y >= 0 && glyph.y + glyph.height <= font->height && glyph.x >= -2 && glyph.x + glyph.width <= glyph.advance + 2);
            CHECK((c == ' ') == (glyph.width == 0));
        }
        // A part of the text at the edges of the screen is the same as in the middle
        for (int scale : {1, 3}) {
            std::vector<uint16_t> whole;
            display.clear(BLACKCOLOR);
            drawText(&display, *font, "g\u00c9W", 100, 100, WHITECOLOR, Align::LEFT, scale);
            for (int y = 0; y < 120; y++)
                for (int x = 0; x < 120; x++)
                    whole.push_back(display.getPixel(90 + x, 90 + y).value);
            for (Vec2 move : {Vec2(-105, 0), Vec2(205, 0), Vec2(0, -105), Vec2(0, 130)}) {
                display.clear(BLACKCOLOR);
                drawText(&display, *font, "g\u00c9W", 100 + move.x, 100 + move.y, WHITECOLOR, Align::LEFT, scale);
                for (int y = 0; y < 120; y++)
                    for (int x = 0; x < 120; x++) {
                        const int px = 90 + x + move.x, py = 90 + y + move.y;
                        if(px >= 0 && px < DISPLAY_WIDTH && py >= 0 && py < DISPLAY_HEIGHT)
                            CHECK(display.getPixel(px, py).value == whole[y * 120 + x]);
                    }
            }
        }
    }
    // Half transparent text is darker
    display.clear(BLACKCOLOR);
    drawText(&display, largeFont, "I", 100, 100, WHITECOLOR, Align::LEFT, 1, 128);
    CHECK(countPixels(WHITECOLOR) == 0 && countPixels(BLACKCOLOR) < DISPLAY_WIDTH * DISPLAY_HEIGHT);

    // Text in several lines stays inside of its width, also with a very long word
    for (const char *text : {"Some words that need several lines, and Donaudampfschifffahrtsgesellschaft", "WWWWWWWWWWWWWWWWWWWWWWWWWW", "a", "a b"}) {
        display.clear(BLACKCOLOR);
        const int bottom = drawWrappedText(&display, normalFont, text, 100, 20, WHITECOLOR, 90, 4);
        CHECK(bottom <= 20 + 4 * normalFont.height && bottom > 20);
        for (int y = 0; y < DISPLAY_HEIGHT; y++)
            for (int x = 0; x < DISPLAY_WIDTH; x++)
                if(x < 98 || x >= 192 || y < 20 || y >= bottom)
                    CHECK(display.getPixel(x, y).value == 0);
    }
    CHECK(drawWrappedText(&display, normalFont, "", 0, 0, WHITECOLOR, 90, 4) == 0);
    drawWrappedText(&display, normalFont, "ab", 0, 0, WHITECOLOR, 1, 4); // Narrower than a letter

    if(folder == NULL)
        return;
    drawTitle(&display, "Fonts");
    drawText(&display, largeFont, "Ninja Frog 12,480", 10, 30, THEME_HIGHLIGHT);
    drawText(&display, normalFont, "Play again? Best: 1,240 (50%)", 10, 70, THEME_TEXT);
    drawText(&display, normalFont, "\u00c9t\u00e9, Gr\u00f6\u00dfe, ma\u00f1ana, \u20ac5 \u2026", 10, 94, THEME_TEXT);
    drawText(&display, smallFont, "Eat, grow, and do not bite yourself! {x: [1, 2]}", 10, 122, THEME_DIM);
    drawText(&display, pixelFont, "SCORE 12480", 10, 146, THEME_TEXT);
    drawText(&display, pixelFont, "LEVEL 4", 10, 160, THEME_HIGHLIGHT, Align::LEFT, 3);
    display.save((std::string(folder) + "/fonts.ppm").c_str());
}

// Usage: engine_test [folder for a picture of the fonts]
int main(int argc, char **argv) {
    testFrameBuffer();
    testPicture();
    testFonts(argc > 1 ? argv[1] : NULL);
    printf("Drawing passed\n");
    return 0;
}
