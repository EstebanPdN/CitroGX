// The portable vectors also run on the ARM11. Keep the two GPU checks on
// the console, where the real command queue and compiled shader are present.
#include <stdbool.h>

bool checkSnesTiles(void);
bool checkSnesObjects(void);
bool checkSnesRows(void);
bool checkSnesScanline(void);
bool checkSnesTransfers(void);
bool checkSnesAudio(void);
bool checkSnesOverlays(void);
#ifdef __3DS__
bool checkSnesPlanes(void);
bool checkRgb5(void);
#endif

static const struct {
    const char* label;
    bool (*check)(void);
} tests[] = {
    {"TILES", checkSnesTiles}, {"OBJECTS", checkSnesObjects},
    {"ROW EFFECTS", checkSnesRows}, {"WINDOWS + MODE 7", checkSnesScanline},
    {"TRANSFERS", checkSnesTransfers}, {"AUDIO", checkSnesAudio},
    {"OVERLAYS", checkSnesOverlays},
#ifdef __3DS__
    {"STENCIL", checkSnesPlanes}, {"RGB5", checkRgb5},
#endif
};
enum { Cases = sizeof(tests) / sizeof(*tests) };

#ifdef __3DS__
#include <citrogx/raster.h>

// Three columns by five rows, in octal. Draw runs to fit the small batch.
static void label(const char* text, int x, int y, int scale, uint32_t color) {
    static const uint16_t letters[] = {
        025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227,
        011152, 055655, 044447, 057755, 057775, 025552, 065644, 025573, 065655,
        034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247
    };
    for (; *text; ++text, x += 4 * scale) {
        unsigned mask = *text >= 'A' && *text <= 'Z' ? letters[*text - 'A'] :
                        *text == '5' ? 074617 : *text == '7' ? 071222 : *text == '+' ? 002720 : 0;
        for (unsigned i = 0; i < 5; ++i) {
            unsigned row = (mask >> (12 - i * 3)) & 7;
            for (unsigned col = 0; col < 3;) {
                unsigned start = col++;
                if (!(row & (4u >> start))) continue;
                while (col < 3 && (row & (4u >> col))) ++col;
                cgxRect(x + start * scale, y + i * scale, (col - start) * scale, scale, color);
            }
        }
    }
}

static bool display(const bool* passed, bool all) {
    const uint32_t green = 0xffa3ed54, red = 0xff7561ff, white = 0xfffff8ef, navy = 0xff281812;
    if (!cgxBegin()) return false;
    cgxScreen(GFX_TOP, true);
    cgxRect(0, 0, 400, 240, navy);
    label("CITROGX", 32, 32, 3, white);
    label("SNES", 32, 78, 11, white);
    label(all ? "PASS" : "FAIL", 256, 92, 6, all ? green : red);
    for (unsigned i = 0; i < Cases; ++i) {
        cgxRect(32 + i * 38, 158, 32, 9, passed[i] ? green : red);
    }
    label("START  EXIT", 32, 199, 2, white);
    cgxScreen(GFX_BOTTOM, true);
    cgxRect(0, 0, 320, 240, navy);
    for (unsigned i = 0; i < Cases; ++i) {
        int y = 19 + 24 * i;
        cgxRect(18, y, 8, 10, passed[i] ? green : red);
        label(tests[i].label, 38, y, 2, white);
        label(passed[i] ? "PASS" : "FAIL", 264, y, 2, passed[i] ? green : red);
    }
    return cgxEnd() && cgxWait(-1);
}
#else
#include <stdio.h>
#endif

int main(void) {
#ifdef __3DS__
    gfxInit(GSP_RGB565_OES, GSP_RGB565_OES, false);
    if (!cgxInit()) {
        gfxExit();
        return 1;
    }
#endif
    bool passed[Cases], all = true;
    for (unsigned i = 0; i < Cases; ++i) {
        passed[i] = tests[i].check();
        all &= passed[i];
#ifndef __3DS__
        printf("%s %s\n", tests[i].label, passed[i] ? "PASS" : "FAIL");
#endif
    }
#ifdef __3DS__
    bool drawn = display(passed, all);
    while (drawn && aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    cgxShutdown();
    gfxExit();
    all &= drawn;
#endif
    return all ? 0 : 1;
}
