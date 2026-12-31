// A postcard drawn once and replayed for both eyes. The checks read the
// actual display transfers, including alpha, after the GPU fence.
#include <citrogx/quads.hpp>
#include <3ds.h>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace citrogx;
constexpr unsigned words = 8192, capacity = 256;
constexpr unsigned bytes = 240 * 400 * sizeof(u32);
constexpr u32 sky = 0x18183BFF, water = 0x162A50FF, sail = 0xFFF4CAFF;
constexpr u32 palette[] = {0xFFF0A8FF, 0xFFDC81FF, 0xFFB361FF, 0xFF925EFF,
                           0xFF735DFF, 0xFF575EFF, 0xF8436BFF, 0xDC3581FF};
constexpr u32 corners[] = {0x53F6C8FF, 0xFFC868FF, 0xFF6F9EFF, 0xC7A3FFFF};
constexpr u32 horizon = 0xF6B976FF, wake = 0x45C8C000;

// Textures use 0xRRGGBBAA words. A vertex carries R,G,B,A in byte order.
void rect(QuadVertex* v, float x, float y, float w, float h, u32 rgba, float depth = 0) {
    for (unsigned i = 0; i < 4; ++i) {
        const float s = float(i & 1), t = float(i >> 1);
        v[i] = {{x + s * w, y + t * h, depth}, {t, .5f}, {s, 1 - t}, __builtin_bswap32(rgba)};
    }
}

struct Card {
    QuadList list;
    u32 *scratch{}, *commands{}, *tiles{}, *target[2]{}, *lcd[2]{};
    gxCmdQueue_s queue{};
    gxCmdEntry_s entries[4]{};
    unsigned sun{}, line{}, boat{}, trail{};
    bool stalled{};

    bool prepare() {
        commands = static_cast<u32*>(linearMemAlign(words * 4, 128));
        scratch = static_cast<u32*>(vramMemAlign(16 * 8 * 4, 128));
        tiles = static_cast<u32*>(linearMemAlign(128 * 4, 128));
        for (unsigned i = 0; i < 2; ++i) {
            target[i] = static_cast<u32*>(vramMemAlign(bytes, 128));
            lcd[i] =
                reinterpret_cast<u32*>(gfxGetFramebuffer(GFX_TOP, gfx3dSide_t(i), nullptr, nullptr));
            if (!target[i] || !lcd[i]) {
                return false;
            }
        }
        if (!commands || !scratch || !tiles || !list.open(capacity) || !list.begin(commands, words)) {
            return false;
        }

        // Use one coordinate axis to select a palette entry and both axes
        // of a second unit to cut a disc out of that band of color.
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const unsigned n = native::texelIndex(x, y, 8);
                const int dx = 2 * x - 7, dy = 2 * y - 7;
                tiles[n] = palette[x];
                tiles[64 + n] = dx * dx + dy * dy <= 64 ? 0xFFFFFFFF : 0;
            }
        }
        if (R_FAILED(GSPGPU_FlushDataCache(tiles, 128 * 4))) {
            return false;
        }

        // The sky, stars, waves and corner marks share a single draw.
        bool full = false;
        auto box = [&](int x, int y, int w, int h, u32 color, int depth = 0) {
            if (auto* v = list.reserve(1)) {
                rect(v, x, y, w, h, color, depth);
            } else {
                full = true;
            }
        };
        box(0, 0, 400, 240, sky);
        box(0, 144, 400, 96, water);
        for (int n = 0; n < 42; ++n) {
            const int x = 20 + (n * 83) % 360, y = 18 + (n * 41) % 106;
            if (x < 130 || x > 270) {
                box(x, y, 2, 2, 0xACA7E3FF);
            }
        }
        for (int n = 0; n < 36; ++n) {
            const int x = 16 + (n * 79) % 352, y = 157 + (n * 29) % 60;
            if (x < 140 || x > 242) {
                box(x, y, 6 + n % 11, 2, 0x345182FF);
            }
        }
        for (int i = 0; i < 4; ++i) {
            box((i & 1) ? 382 : 0, (i & 2) ? 234 : 0, 18, 6, corners[i]);
            box((i & 1) ? 394 : 0, (i & 2) ? 222 : 0, 6, 18, corners[i]);
        }
        sun = list.used();
        box(144, 28, 112, 112, 0);
        line = list.used();
        box(0, 144, 400, 6, horizon);
        boat = list.used();
        box(198, 158, 4, 38, sail, 5);
        for (int i = 0; i < 7; ++i) {
            box(192 - i * 3, 164 + i * 4, 4 + i * 3, 4, sail, 5);
            box(204, 171 + i * 3, 3 + i * 2, 3, 0xFF7964FF, 5);
        }
        box(171, 196, 58, 5, 0xEE6E68FF, 5);
        box(177, 201, 46, 4, 0xB34364FF, 5);
        trail = list.used();
        box(182, 210, 36, 3, wake);
        return !full;
    }

    bool bounds() {
        QuadView view{target[0], 240, 400, true};
        QuadTexture bad{tiles, 7, 8};
        const bool rejected = !list.reserve(list.available() + 1) && !list.draw(view, list.used(), 1) &&
                              !list.draw(view, 0, 1, &bad) && !list.draw(view, 0, 1, nullptr, &bad);
        const QuadTexture mat{scratch, 16, 8};
        const auto saved = list.used();
        if (list.nearest(view, {0, 0, 11, 9}, mat, {0, 0, 8, 8}, mat) || list.used() != saved) {
            return false;
        }
        view.right = 241;
        view.top = 400;
        if (list.nearest(view, {0, 0, 11, 9}, {tiles, 8, 8}, {0, 0, 8, 8}, mat) ||
            list.used() != saved) {
            return false;
        }
        return rejected && !list.draw(view, 0, 1) && list.wordsUsed() == 0 && !list.split().words;
    }

    bool draw() {
        const QuadTexture colors{tiles, 8, 8}, mask{tiles + 64, 8, 8};
        QuadList::Segment parts[2]{};
        for (unsigned i = 0; i < 2; ++i) {
            QuadView view{target[i], 240, 400, true, true};
            view.eye = i ? 1 : -1;
            if (!list.draw(view, 0, sun)) {
                return false;
            }
            view.replace = false;
            if (!list.draw(view, sun, 1, &colors, &mask)) {
                return false;
            }
            auto clipped = view;
            clipped.right = 240;
            clipped.bottom = 48;
            clipped.top = 352;
            if (!list.draw(clipped, line, 1) || !list.draw(view, boat, trail - boat)) {
                return false;
            }
            view.replace = true;
            if (!list.draw(view, trail, 1)) {
                return false;
            }
            // A small star. Both axes use a non-integer enlargement.
            if (!list.nearest(view, {94, 64, 11, 9}, mask, {0, 0, 8, 8}, {scratch, 16, 8})) {
                return false;
            }
            parts[i] = list.split();
            if (!parts[i].words) {
                return false;
            }
        }
        if (R_FAILED(GSPGPU_FlushDataCache(commands, list.wordsUsed() * 4)) ||
            R_FAILED(GSPGPU_FlushDataCache(list.vertices(), list.used() * 4 * sizeof(QuadVertex)))) {
            return false;
        }
        queue.entries = entries;
        queue.maxEntries = 4;
        GX_BindQueue(&queue);
        constexpr u32 dim = GX_BUFFER_DIM(240, 400);
        for (unsigned i = 0; i < 2; ++i) {
            GX_ProcessCommandList(parts[i].data, parts[i].words * 4, 0);
            GX_DisplayTransfer(target[i], dim, lcd[i], dim,
                               GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                                   GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
        }
        GX_BindQueue(nullptr);
        if (queue.numEntries != 4) {
            return false;
        }
        gxCmdQueueRun(&queue);
        stalled = !gxCmdQueueWait(&queue, SYSCLOCK_ARM11 * 2LL);
        if (stalled) {
            return false;
        }
        gxCmdQueueStop(&queue);
        gfxScreenSwapBuffers(GFX_TOP, true);
        return R_SUCCEEDED(GSPGPU_InvalidateDataCache(lcd[0], bytes)) &&
               R_SUCCEEDED(GSPGPU_InvalidateDataCache(lcd[1], bytes));
    }

    bool check() const {
        unsigned samples = 0, failures = 0;
        auto probe = [&](unsigned eye, const char* label, unsigned x, unsigned y, u32 expected) {
            ++samples;
            const u32 pixel = lcd[eye][x * 240 + 239 - y];
            if (pixel != expected && failures++ < 5) {
                std::printf(" %c %-8s %08lX / %08lX\n", "LR"[eye], label, (unsigned long)pixel,
                            (unsigned long)expected);
            }
        };
        for (unsigned i = 0; i < 2; ++i) {
            for (unsigned j = 0; j < 4; ++j) {
                probe(i, "corner", j & 1 ? 399 : 0, j & 2 ? 239 : 0, corners[j]);
            }
            probe(i, "mask", 147, 32, sky);
            probe(i, "palette", 200, 32, palette[0]);
            probe(i, "palette", 200, 107, palette[5]);
            probe(i, "clip", 47, 146, water);
            probe(i, "clip", 48, 146, horizon);
            probe(i, "clip", 351, 146, horizon);
            probe(i, "clip", 352, 146, water);
            for (unsigned y = 0; y < 9; ++y) {
                for (unsigned x = 0; x < 11; ++x) {
                    const int dx = 2 * int((2 * x + 1) * 4 / 11) - 7;
                    const int dy = 2 * int((2 * y + 1) * 4 / 9) - 7;
                    probe(i, "nearest", 94 + x, 64 + y, dx * dx + dy * dy <= 64 ? 0xFFFFFFFF : 0);
                }
            }
            probe(i, "alpha", 200, 211, wake);
            probe(i, "mast", i ? 205 : 195, 160, sail);
            probe(i, "offset", i ? 195 : 205, 160, water);
        }
        std::printf("\n %s   %u / %u pixel probes\n", failures ? "FAIL" : "PASS", samples - failures,
                    samples);
        return !failures;
    }

    void close() {
        if (stalled) {
            return; // The GPU can still own the commands and their input.
        }
        list.close();
        if (scratch) {
            vramFree(scratch);
        }
        if (tiles) {
            linearFree(tiles);
        }
        if (commands) {
            linearFree(commands);
        }
        for (auto* p : target) {
            if (p) {
                vramFree(p);
            }
        }
    }
};
Card card;
} // namespace

int main() {
    gfxInit(GSP_RGBA8_OES, GSP_RGB565_OES, false);
    gfxSet3D(true);
    consoleInit(GFX_BOTTOM, nullptr);
    std::printf("\x1b[2;2HCitroGX  /  QuadList\n\n LCD corners and scissor edges\n"
                " Palette and mask coordinates\n Alpha-zero replacement\n Stereo vertex replay\n\n");
    bool ok = false;
    if (!card.prepare()) {
        std::printf(" FAIL   Setup\n");
    } else if (!card.bounds()) {
        std::printf(" FAIL   Bounds\n");
    } else if (!card.draw()) {
        std::printf(" FAIL   %s\n", card.stalled ? "GPU timeout" : "Commands or readback");
    } else {
        std::printf(" PASS   Bounds and submission\n");
        ok = card.check();
    }
    std::printf("\n START  Exit\n");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        gspWaitForVBlank();
    }
    card.close();
    gfxExit();
    return ok ? 0 : 1;
}
