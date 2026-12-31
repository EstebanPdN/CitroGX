#ifndef CITROGX_TEST_GBA_RUNTIME_H
#define CITROGX_TEST_GBA_RUNTIME_H
#include <citrogx/gba.h>

#define REQUIRE_GBA(expr)                                                                              \
    do {                                                                                               \
        if (!(expr))                                                                                   \
            return __LINE__;                                                                           \
    } while (0)

static unsigned checkGbaSupport(void) {
    REQUIRE_GBA(cgxGbaKeyInput(0, 0) == 1023);
    REQUIRE_GBA(cgxGbaKeyInput(0x90000301u, 0x301) == (1023 ^ 0x90));
    REQUIRE_GBA(cgxGbaKeyInput(0xffffffffu, 0) == 0);
    CgxGbaDivision d = cgxGbaDivMod(-9, 4);
    REQUIRE_GBA(d.quotient == -2 && d.remainder == -1);
    REQUIRE_GBA(cgxGbaDivMod(INT32_MIN, -1).quotient == INT32_MIN);
    REQUIRE_GBA(cgxGbaDivMod(7, 0).quotient == 0);
    REQUIRE_GBA(cgxGbaSqrt(0) == 0 && cgxGbaSqrt(288) == 16 && cgxGbaSqrt(289) == 17);
    REQUIRE_GBA(cgxGbaSqrt(UINT32_MAX) == 65535);
    const uint8_t fields[] = {128, 176, 177, 207, 255};
    const uint8_t good[] = {27}, bad[] = {4};
    uint8_t out[5];
    REQUIRE_GBA(cgxGbaTrackDurations(out, 5, fields, 5, good, 1));
    REQUIRE_GBA(out[0] == 0 && out[1] == 96 && !out[2] && !out[3] && out[4] == 96);
    REQUIRE_GBA(!cgxGbaTrackDurations(out, 5, fields, 5, bad, 1));
    REQUIRE_GBA(!cgxGbaTrackDurations(out, 5, fields, 5, good, 0));
    REQUIRE_GBA(cgxGbaMix555(31, 0x7c00, CGX_GBA_FX_ALPHA, 8, 8, 0) == 0x3c0f);
    REQUIRE_GBA(cgxGbaMix555(31, 31, CGX_GBA_FX_ALPHA, 16, 16, 0) == 31);
    REQUIRE_GBA(cgxGbaMix555(0, 0, CGX_GBA_FX_BRIGHTEN, 0, 0, 32) == 0x7fff);
    REQUIRE_GBA(cgxGbaMix555(31, 0, CGX_GBA_FX_DARKEN, 0, 0, 8) == 16);
    return 0;
}

static unsigned checkGbaAssets(void) {
    const uint8_t location[] = {4, 0, 0, 8};
    uint32_t offset = 0;
    REQUIRE_GBA(cgxGbaAssetOffset(location, 0x08000000, 12, 8, &offset) && offset == 4);
    REQUIRE_GBA(!cgxGbaAssetOffset(location, 0x08000000, 12, 9, &offset));
    REQUIRE_GBA(!cgxGbaAssetOffset(location, 0x08000005, 12, 1, &offset));
    uint8_t scratch[12] = {0};
    REQUIRE_GBA(cgxGbaFill(scratch + 1, 8, 0x11223344, 2, 4));
    REQUIRE_GBA(scratch[1] == 0x44 && scratch[4] == 0x11 && scratch[5] == 0x44 && !scratch[9]);
    REQUIRE_GBA(cgxGbaCopy(scratch + 3, 8, scratch + 1, 8, 4, 2));
    REQUIRE_GBA(scratch[3] == 0x44 && scratch[10] == 0x11);
    REQUIRE_GBA(!cgxGbaCopy(scratch, 12, scratch, 12, SIZE_MAX, 2));
    REQUIRE_GBA(!cgxGbaFill(scratch, 12, 7, 1, 0));
    REQUIRE_GBA(!cgxGbaCopy(scratch, 12, scratch, 3, 2, 2));
    const uint8_t compressed[] = {16, 10, 0, 0, 32, 6, 9, 0x50, 1};
    size_t length;
    REQUIRE_GBA(cgxGbaUnpackLz10(scratch, 10, compressed, sizeof compressed, &length));
    REQUIRE_GBA(length == 10);
    for (unsigned i = 0; i < 10; ++i) {
        REQUIRE_GBA(scratch[i] == (i & 1 ? 9 : 6));
    }
    for (size_t i = 0; i < sizeof compressed; ++i) {
        REQUIRE_GBA(!cgxGbaUnpackLz10(scratch, 10, compressed, i, &length) && !length);
    }
    /* Maximum run and an uneven three-byte repeat, with a sentinel past the buffer. */
    uint8_t expanded[20] = {0};
    expanded[19] = 123;
    const uint8_t repeated[] = {16, 19, 0, 0, 64, 42, 0xf0, 0};
    REQUIRE_GBA(cgxGbaUnpackLz10(expanded, 19, repeated, sizeof repeated, &length));
    REQUIRE_GBA(length == 19 && expanded[19] == 123);
    for (unsigned i = 0; i < 19; ++i) REQUIRE_GBA(expanded[i] == 42);
    const uint8_t uneven[] = {16, 11, 0, 0, 16, 1, 2, 3, 0x50, 2};
    REQUIRE_GBA(cgxGbaUnpackLz10(expanded, 11, uneven, sizeof uneven, &length));
    REQUIRE_GBA(length == 11 && expanded[11] == 42);
    for (unsigned i = 0; i < 11; ++i) REQUIRE_GBA(expanded[i] == i % 3 + 1);
    const uint8_t invalid[] = {16, 3, 0, 0, 128, 0, 0};
    REQUIRE_GBA(!cgxGbaUnpackLz10(scratch, 10, invalid, sizeof invalid, &length));
    REQUIRE_GBA(!cgxGbaUnpackLz10(scratch, 9, compressed, sizeof compressed, &length));
    return 0;
}

static unsigned checkGbaBatches(void) {
    uint8_t owners = 0;
    REQUIRE_GBA(cgxGbaShareTile(&owners, 3, true) == CGX_GBA_FIRST_OWNER);
    REQUIRE_GBA(cgxGbaShareTile(&owners, 3, true) == CGX_GBA_UNCHANGED);
    REQUIRE_GBA(cgxGbaShareTile(&owners, 1, true) == CGX_GBA_SHARED && owners == 10);
    REQUIRE_GBA(cgxGbaShareTile(&owners, 3, false) == CGX_GBA_SHARED && owners == 2);
    REQUIRE_GBA(cgxGbaShareTile(&owners, 1, false) == CGX_GBA_LAST_OWNER && !owners);
    const uint32_t bits[] = {0x80000002u, 1, 0xfffffffeu};
    CgxGbaSpan spans[2];
    REQUIRE_GBA(!cgxGbaDirtySpans(bits, 1, 0, spans));
    REQUIRE_GBA(cgxGbaDirtySpans(bits, 66, 32, spans) == 2);
    REQUIRE_GBA(spans[0].first == 1 && spans[0].end == 33);
    REQUIRE_GBA(spans[1].first == 65 && spans[1].end == 66);
    REQUIRE_GBA(cgxGbaDirtySpans(bits, 66, 33, spans) == 1 && spans[0].end == 66);
    REQUIRE_GBA(!cgxGbaDrawsFit(64, 65, 0) && !cgxGbaDrawsFit(64, 0, SIZE_MAX));
    REQUIRE_GBA(cgxGbaDrawsFit(160, 32, 2) && !cgxGbaDrawsFit(159, 32, 2));
    uint16_t indices[12];
    REQUIRE_GBA(!cgxGbaQuadIndices(indices, 11, 2) && !cgxGbaQuadIndices(indices, SIZE_MAX, 16385));
    REQUIRE_GBA(cgxGbaQuadIndices(indices, 12, 2));
    const uint16_t expected[] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
    REQUIRE_GBA(!memcmp(indices, expected, sizeof indices));
    const uint16_t control[] = {0, 1, 0, 128, 128, 0};
    CgxGbaSpan strip = cgxGbaNextStrip(control, 6, 0, 6);
    REQUIRE_GBA(strip.end == 3 && cgxGbaReduceStrip(&strip) && strip.end == 2);
    REQUIRE_GBA(cgxGbaReduceStrip(&strip) && strip.end == 1 && !cgxGbaReduceStrip(&strip));
    REQUIRE_GBA(cgxGbaNextStrip(control, 6, 3, 100).end == 5);
    return 0;
}

static unsigned checkGbaGeometry(void) {
    static uint8_t map[8192];
    for (unsigned i = 0; i < 4; ++i) {
        map[2048 * i] = (uint8_t)(i + 1);
        map[2048 * i + 1] = 0xbc;
    }
    CgxGbaSample sample;
    REQUIRE_GBA(cgxGbaTextSample(map, sizeof map, 3, false, -255, 259, &sample));
    REQUIRE_GBA(sample.tile == 4 && sample.palette == 11 && sample.x == 6 && sample.y == 4);
    REQUIRE_GBA(cgxGbaTextSample(map, sizeof map, 2, true, 256, 256, &sample));
    REQUIRE_GBA(sample.tile == 2 && sample.palette == 0);
    REQUIRE_GBA(!cgxGbaTextSample(map, 6145, 3, false, 256, 256, &sample));
    map[15] = 64;
    REQUIRE_GBA(!cgxGbaAffineTile(map, sizeof map, 0, false, -1, 3, &sample));
    REQUIRE_GBA(cgxGbaAffineTile(map, sizeof map, 0, true, -1, 3, &sample));
    REQUIRE_GBA(sample.tile == 64 && sample.x == 7 && sample.y == 3);
    static uint16_t oam[512];
    oam[0] = 0x2000;
    oam[1] = 0x4000;
    oam[2] = 7;
    CgxGbaObject obj;
    REQUIRE_GBA(cgxGbaReadObject(oam, 0, 240, 160, false, &obj));
    REQUIRE_GBA(cgxGbaSpriteSample(&obj, true, 9, 10, &sample) && sample.tile == 13);
    REQUIRE_GBA(cgxGbaSpriteSample(&obj, false, 9, 10, &sample) && sample.tile == 40);
    obj.affine = true;
    obj.pa = obj.pd = 0;
    REQUIRE_GBA(cgxGbaSpriteSample(&obj, true, 0, 0, &sample) && sample.tile == 13);
    REQUIRE_GBA(!cgxGbaSpriteSample(&obj, true, 16, 0, &sample));
    /* The last tiles continue at the first ones. */
    oam[1] = 0xc000;
    oam[2] = 1022;
    REQUIRE_GBA(cgxGbaReadObject(oam, 0, 240, 160, false, &obj) && obj.width == 64);
    REQUIRE_GBA(cgxGbaSpriteSample(&obj, true, 63, 31, &sample) && sample.tile == 60);
    REQUIRE_GBA(cgxGbaSpriteSample(&obj, true, 0, 0, &sample) && sample.tile == 1022);
    CgxVertex quad[4];
    CgxRect rect = {0, 0, 8, 8};
    REQUIRE_GBA(cgxGbaTileQuad(quad, 63, 64, true, false, rect, 16, 16, 0));
    REQUIRE_GBA(quad[0].u == 4096 && quad[0].v == 512 && quad[2].u == 3584 && quad[2].v == 0);
    REQUIRE_GBA(quad[0].x == -1 && quad[0].y == 1 && quad[2].x == 0 && quad[2].y == 0);
    REQUIRE_GBA(!cgxGbaTileQuad(quad, 64, 64, false, false, rect, 16, 16, 0));
    return 0;
}
#undef REQUIRE_GBA
#endif
