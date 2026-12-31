// Contract vectors shared by the portable tests and the 3DS test program.
#include <citrogx/snes/objects.h>
#include <citrogx/snes/rows.h>
#include <citrogx/snes/transfers.h>

bool checkSnesObjects(void) {
    uint16_t oam[CGX_SNES_OAM_WORDS] = {0};
    oam[254] = 0xfcf9;
    oam[255] = 0xfb2f;
    oam[271] = 0xc000;
    CgxSnesObject obj = cgxSnesObject(oam, 127);
    if (obj.x != 505 || obj.y != 252 || !obj.large || cgxSnesObjectRow(obj, 1, 0) != 5 ||
        cgxSnesObjectX(obj, 0, 0) != -7 || cgxSnesObjectX(obj, 8, 72) != 1 ||
        cgxSnesObjectSize(2, obj.large) != 64 || cgxSnesObjectSize(2, false) != 8) {
        return false;
    }
    // Both flips select the opposite corner. The low tile nibble wraps.
    CgxSnesObjectTile t = cgxSnesObjectTile(obj, 0, 0, 16, 16, 0, 0x4000);
    if (!t.flipX || !t.flipY || !t.arithmetic || t.palette != 208 ||
        t.address != 0x4300 || t.depth != 0xe400 || t.row != 0) {
        return false;
    }
    // The rows of the table wrap inside each bank, like the columns.
    for (unsigned bank = 0; bank < 2; ++bank) {
        CgxSnesObject last = obj;
        last.attr = 0xf0 | bank << 8;
        t = cgxSnesObjectTile(last, 1, 8, 16, 16, 0, 0x1000);
        if (t.address != bank * 0x1000u + 16) {
            return false;
        }
    }
    CgxSnesLineBudget b = cgxSnesLineBudget(false);
    if (cgxSnesObjectColumns(&b, -8, 0, 8, 8, 0, 256) != 0 || b.objects != 32 ||
        cgxSnesObjectColumns(&b, -7, 8, 8, 8, 0, 256) != 0 || b.columns != 34) {
        return false;
    }
    for (int i = 0; i < 32; ++i) {
        if (cgxSnesObjectColumns(&b, 0, 0, 8, 8, 0, 256) != 1) return false;
    }
    if (b.objects || b.columns != 2 || cgxSnesObjectColumns(&b, 0, 0, 8, 8, 0, 256)) {
        return false;
    }
    b = cgxSnesLineBudget(false);
    for (int i = 0; i < 4; ++i) {
        if (cgxSnesObjectColumns(&b, 0, 3, 64, 64, 0, 256) != 255) return false;
    }
    if (cgxSnesObjectColumns(&b, -8, 0, 64, 64, 0, 256) != 6 || b.columns) return false;
    b = cgxSnesLineBudget(true);
    return cgxSnesObjectColumns(&b, 248, 0, 64, 64, 0, 256) == 1 &&
           cgxSnesObjectColumns(&b, 248, 0, 64, 64, -72, 328) == 255;
}

bool checkSnesRows(void) {
    const uint16_t win[] = {0x8f10, 0x8018, 0x7020};
    const uint16_t scroll[] = {0x301, 0x1000};
    const uint16_t scale[] = {256, 0xff80};
    CgxSnesRow base = {.y3 = 9, .window2 = 123};
    CgxSnesTracks tracks = {.window1 = win, .windowRows = 3, .scroll1 = scroll, .scrollRows = 2,
                             .scaleY = scale, .scaleRows = 2, .cameraX = 1, .split = 2, .splitX = 1056};
    CgxSnesRow out[4] = {{.x1 = 7}};
    if (cgxSnesRows(out, 3, 3, base, &tracks) || out[0].x1 != 7 ||
        !cgxSnesRows(out, 4, 3, base, &tracks) || out[0].x1 != 768 || out[0].y3 != 9 ||
        out[1].x1 != 1023 || out[1].x3 != 32 || out[1].y3 || out[1].scrollPrev ||
        out[1].scrollPrev2 != 4 || out[1].mapPrev != 255 || out[2].mapX != 4096 ||
        out[3].window1 != 0x7020 || out[3].window2 != 123 || out[3].scaleY != -128) {
        return false;
    }
    for (unsigned mode = 0; mode < 16; ++mode) {
        for (unsigned inside = 0; inside < 2; ++inside) {
            unsigned clip = (mode & 4) ? 1u + inside : 0;
            unsigned prevent = (mode & 8) ? 1u + inside : 0;
            unsigned expected = mode & 4 ? mode & ~2u : mode; // No half with a black main screen.
            if (cgxSnesComposition(mode & 1, mode & 2, clip, prevent, inside, false) != expected ||
                cgxSnesComposition(mode & 1, mode & 2, clip, prevent, inside, true) != 12) {
                return false;
            }
        }
    }
    return cgxSnesBrightness(15, false) == 0xffffffff &&
           cgxSnesBrightness(8, false) == 0xff888888 && cgxSnesBrightness(15, true) == 0xff000000;
}

typedef struct {
    unsigned n, fail, first[3], count[3];
} Runs;
static bool upload(void* user, unsigned first, unsigned count) {
    Runs* r = user;
    if (r->n == 3) return false;
    r->first[r->n] = first;
    r->count[r->n++] = count;
    return first != r->fail;
}

bool checkSnesTransfers(void) {
    uint16_t dst[10] = {0}, src[] = {13, 19, 27};
    uint8_t bytes[1 + sizeof(src)];
    memcpy(bytes + 1, src, sizeof(src));
    if (!cgxSnesCopyWords(dst, 10, 7, 1, bytes + 1, 3) ||
        memcmp(dst + 7, src, sizeof(src)) || dst[6] ||
        cgxSnesCopyWords(dst, 10, 8, 1, bytes + 1, 3) || dst[8] != 19) {
        return false;
    }
    if (!cgxSnesCopyWords(dst, 10, 1, 4, src, 3) || dst[1] != 13 || dst[5] != 19 ||
        dst[9] != 27 || cgxSnesFillWords(dst, 10, 1, 4, 7, 4) || dst[1] != 13 ||
        cgxSnesCopyWords(dst, 10, 1, SIZE_MAX, src, 3) ||
        !cgxSnesFillWords(dst, 10, 6, 1, 11, 3) || dst[6] != 11 || dst[8] != 11) {
        return false;
    }
    const uint8_t values[] = {0x12, 0x34};
    if (!cgxSnesCopyLane(dst, 10, 8, 1, values, 2, true) || dst[8] != 0x120b ||
        !cgxSnesCopyLane(dst, 10, 8, 1, values, 2, false) || dst[8] != 0x1212 ||
        dst[9] != 0x3434 || cgxSnesCopyLane(dst, 10, 9, 1, values, 2, false) ||
        dst[9] != 0x3434) return false;
    uint32_t dirty[] = {0xc0000000u, 0xffffffffu, 0x80000013u};
    Runs r = {.fail = 68};
    if (cgxSnesUploadDirty(dirty, 69, upload, &r) || r.n != 2 ||
        r.first[0] != 30 || r.count[0] != 36 || r.count[1] != 1 ||
        dirty[0] || dirty[1] || dirty[2] != 0x80000010u) {
        return false;
    }
    r.fail = 0;
    return cgxSnesUploadDirty(dirty, 69, upload, &r) && r.n == 3 &&
           r.first[2] == 68 && dirty[2] == 0x80000000u;
}
