// Night train. One synthetic scanline table, one planar OBJ and projected
// bridge piers. Compare both full LCD transfers with integer source pixels.
#include <3ds.h>
#include <citrogx/snes.hpp>
#include "snes_bitmap.hpp"
#include "snes_effects.hpp"
#include "snes_video.hpp"
#include "snes_math.hpp"
#include "snes_tiles.hpp"
#include "snes_spans.hpp"
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {
using namespace citrogx;
using namespace citrogx::snes;
constexpr unsigned W = 400, H = 240, T = 512, U = 256, words = 16384;
constexpr QuadRect screen{0, 0, W, H};
constexpr u32 dark = 0x171930ff, sun = 0xffedbaff, glint = 0xf6a075ff;
constexpr unsigned horizon = 164;
// The palette and mask use the same layout as a tiled GPU texture.
struct alignas(128) Art {
    u32 lake[T * U];
    u32 carriage[64];
    u32 mask[64];
    SpanPalette stone;
};

constexpr int distance(int a, int b) {
    return a > b ? a - b : b - a;
}
constexpr unsigned hash(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    return x;
}
constexpr u32 mix(u32 a, u32 b, unsigned t, unsigned n) {
    u32 c = 255;
    for (int s = 8; s <= 24; s += 8) {
        c |= ((((a >> s) & 255) * (n - t) + ((b >> s) & 255) * t) / n) << s;
    }
    return c;
}

// Five ridges. The sky above the tallest ridge is also reflected in the water.
u32 landscape(int x, int y) {
    u32 c = y < 76 ? mix(0x192158ff, 0xb66396ff, y, 76) : mix(0xb66396ff, 0xffb36eff, y - 76, 88);
    if (y < 64 && (hash(x + W * y) & 255) == 0) {
        c = 0xffdfc1ff;
    }
    const int r = (x - 284) * (x - 284) + (y - 68) * (y - 68);
    if (r <= 33 * 33) {
        c = y < 67 ? sun : 0xffd191ff;
    }
    if ((y == 73 || y == 77 || y == 83) && distance(x, 277) < 56) {
        c = 0xf9928bff;
    }
    constexpr int peak[]{-10, 83, 146, 209, 323, 406, 497};
    constexpr int crest[]{81, 43, 88, 67, 98, 51, 86};
    for (int i = 0; i < 7; ++i) {
        const int dx = x - peak[i];
        const int edge =
            crest[i] + distance(x, peak[i]) * ((i & 1) ? 9 : 6) / 10 + int(hash(x / 3) % 4);
        if (y < edge) {
            continue;
        }
        const bool west = dx * 3 < -(y - crest[i]);
        c = west ? 0x95558bff : 0x5b4885ff;
        if (y < crest[i] + 15 + int(hash(x / 4) % 8) && y - edge < 19 - distance(x, peak[i]) / 3) {
            c = west ? 0xf9bdacff : 0xc197c3ff;
        }
    }
    const int forest = 126 + (x / 11 % 5) + distance((x + 18) % 151, 75) / 4;
    const int tree = forest - int(hash(x / 7) % 19) + distance(x % 7, 3) * 4;
    if (y >= forest || y >= tree) {
        c = 0x393969ff;
    }
    if (y >= 151 + distance(x % 115, 57) / 6) {
        c = 0x252a51ff;
    }
    return c;
}

constexpr const char* train[] = {"00000000", "01111110", "12222221", "13413413",
                                 "13413413", "12222221", "01511510", "00500500"};
constexpr std::array<u16, 16> colors{0, 0x14c3, 0x15df, 0x5fff, 0x2f7f, 0x0421};

struct Picture {
    QuadList list;
    Art* art{};
    u32 *commands{}, *target[2]{}, *lcd[2]{};
    gxCmdQueue_s queue{};
    gxCmdEntry_s entries[4]{};
    ScanRow rows[H]{};
    u32 reference[W * H]{};
    bool inFlight{};

    bool open() {
        auto* memory = linearMemAlign(sizeof(Art), 128);
        if (!memory) {
            return false;
        }
        art = ::new (memory) Art;
        commands = static_cast<u32*>(linearMemAlign(words * 4, 128));
        for (unsigned i = 0; i < 2; ++i) {
            target[i] = static_cast<u32*>(vramMemAlign(W * H * 4, 128));
            lcd[i] =
                reinterpret_cast<u32*>(gfxGetFramebuffer(GFX_TOP, gfx3dSide_t(i), nullptr, nullptr));
            if (!target[i] || !lcd[i]) {
                return false;
            }
        }
        if (!commands || !list.open(4096) || !list.begin(commands, words)) {
            return false;
        }
        for (unsigned y = 0; y < U; ++y) {
            for (unsigned x = 0; x < T; ++x) {
                const int row = y < horizon ? y : 2 * horizon - 1 - y;
                auto c = landscape(x, row);
                if (y >= horizon) {
                    c = mix(c, 0x111d48ff, y - horizon + 28, 128);
                    if ((hash(y * 271 + x / 10) & 63) == 0) {
                        c = 0x9673a5ff;
                    }
                    if (distance(x, 284) < int(27 + (y - horizon) / 3) &&
                        (hash(y * 71 + x / 13) & 3) == 0) {
                        c = glint;
                    }
                }
                art->lake[native::texelIndex(x, y, T)] = c;
            }
        }
        // The input is row-major indices. Exercise both conversion directions.
        std::array<u8, 64> sprite{};
        for (unsigned y = 0; y < 8; ++y) {
            for (unsigned x = 0; x < 8; ++x) {
                sprite[y * 8 + x] = train[y][x] - '0';
            }
        }
        std::array<u8, 32> bits{};
        if (!writePlanar(bits, {sprite, 8, 8, 8}, 4) || !tileRGBA8(art->carriage, bits, 4, colors)) {
            return false;
        }
        std::array<u16, 256> stone{};
        stone[1] = 0x20c3;
        stone[2] = 0x3ceb;
        art->stone.update(stone, 15, false);
        checker(art->mask);
        return R_SUCCEEDED(GSPGPU_FlushDataCache(art, sizeof(Art)));
    }

    // Negative scroll crosses the wrap at the left edge of the lake.
    int scroll(unsigned y, int eye) const {
        return eye * 2 + (y < horizon ? 0 : int(hash(y / 2) % 13) - 6);
    }
    bool record(unsigned side) {
        const int eye = side ? 1 : -1;
        QuadView view{target[side], H, W, true, true};
        view.eye = eye;
        for (unsigned y = 0; y < H; ++y) {
            rows[y] = {std::int16_t(scroll(y, eye)), 0};
        }
        if (!drawLayer(list, view, {art->lake, T, U}, {screen, T, U, {}, rows})) {
            return false;
        }
        const auto piers = list.used();
        for (int x = 20; x < 400; x += 72) {
            // The waist of each pier is a shared integer row boundary.
            for (SpanRun run : {SpanRun{130, 150, (x - 11) * 256, (x + 11) * 256, 64, -64},
                                SpanRun{150, 186, (x - 6) * 256, (x + 6) * 256, -32, 32}}) {
                const auto n = spanQuads(run, screen);
                auto* v = list.reserve(n);
                if (!v || !writeSpans({v, 4 * n}, run, screen, art->stone.paint(1, 2, 1, 1))) {
                    return false;
                }
            }
        }
        const auto palette = art->stone.image();
        const QuadTexture mask{art->mask, 8, 8, native::PixelFormat::RGBA8, true};
        if (!list.draw(view, piers, list.used() - piers, &palette, &mask)) {
            return false;
        }
        const auto deck = list.used();
        for (int y : {126, 130, 132}) {
            SpanLine line{0, std::int16_t(y), 399, std::int16_t(y), std::uint8_t(y == 126 ? 1 : 3)};
            auto n = lineQuads(line, screen);
            auto* v = list.reserve(n);
            if (!v || !writeLine({v, 4 * n}, line, screen, {vertexColor(dark)})) {
                return false;
            }
        }
        if (!list.draw(view, deck, list.used() - deck)) {
            return false;
        }
        const auto cars = list.used();
        for (unsigned x = 100; x < 260; x += 20) {
            auto* v = list.reserve(1);
            if (!v || !imageQuad({v, 4}, {x, 108, 16, 16}, {0, 0, 8, 8}, 8, 8, false, false, 1)) {
                return false;
            }
        }
        const QuadTexture tile{art->carriage, 8, 8};
        view.replace = false;
        return list.draw(view, cars, list.used() - cars, &tile);
    }

    bool submit() {
        QuadList::Segment parts[2]{};
        for (unsigned i = 0; i < 2; ++i) {
            if (!record(i)) {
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
        constexpr auto dim = GX_BUFFER_DIM(H, W);
        bool ok = true;
        for (unsigned i = 0; i < 2; ++i) {
            ok &= R_SUCCEEDED(GX_ProcessCommandList(parts[i].data, parts[i].words * 4, 0));
            ok &= R_SUCCEEDED(GX_DisplayTransfer(target[i], dim, lcd[i], dim,
                                                 GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                                                     GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8)));
        }
        GX_BindQueue(nullptr);
        if (!ok || queue.numEntries != 4) {
            return false;
        }
        inFlight = true;
        gxCmdQueueRun(&queue);
        if (!gxCmdQueueWait(&queue, SYSCLOCK_ARM11 * 2LL)) {
            return false;
        }
        gxCmdQueueStop(&queue);
        inFlight = false;
        gfxScreenSwapBuffers(GFX_TOP, true);
        return true;
    }

    bool compare(unsigned side) {
        if (R_FAILED(GSPGPU_InvalidateDataCache(lcd[side], sizeof(reference)))) {
            return false;
        }
        const int eye = side ? 1 : -1;
        for (unsigned y = 0; y < H; ++y) {
            for (unsigned x = 0; x < W; ++x) {
                const auto col = (x + unsigned(scroll(y, eye))) & (T - 1);
                reference[y * W + x] = art->lake[native::texelIndex(col, y, T)];
            }
        }
        // Build the expected picture from scanline samples, without vertices.
        for (int x = 20; x < 400; x += 72) {
            for (int y = 130; y < 186; ++y) {
                int l = x + (y < 150 ? -11 + (y - 130) / 4 : -6 - ((y - 150) + 7) / 8);
                int r = x + (y < 150 ? 11 - ((y - 130) + 3) / 4 : 6 + (y - 150) / 8);
                for (int i = l; i <= r; ++i) {
                    reference[y * W + i + eye] = bgr555((i ^ y) & 1 ? 0x3ceb : 0x20c3);
                }
            }
        }
        for (unsigned y = 126; y <= 133; ++y) {
            if (y == 126 || y >= 129) {
                for (unsigned x = 0; x < W; ++x) {
                    reference[y * W + x] = dark;
                }
            }
        }
        for (unsigned x = 100; x < 260; x += 20) {
            for (unsigned y = 0; y < 16; ++y) {
                for (unsigned i = 0; i < 16; ++i) {
                    unsigned index = train[y / 2][i / 2] - '0';
                    if (index) {
                        reference[(y + 108) * W + x + i + eye] = bgr555(colors[index]);
                    }
                }
            }
        }
        unsigned errors = 0;
        for (unsigned y = 0; y < H; ++y) {
            for (unsigned x = 0; x < W; ++x) {
                const auto got = lcd[side][x * H + H - 1 - y], want = reference[y * W + x];
                if (got != want && errors++ < 2) {
                    std::printf(" %u,%u %08lx / %08lx\n", x, y, (unsigned long)got,
                                (unsigned long)want);
                }
            }
        }
        std::printf(" %-6s %lu / 96000 pixels\n", side ? "Right" : "Left",
                    (unsigned long)(W * H - errors));
        return !errors;
    }

    void close() {
        if (inFlight) {
            return;
        }
        list.close();
        if (art) {
            art->~Art();
            linearFree(art);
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
Picture scene;
} // namespace

int main() {
    gfxInit(GSP_RGBA8_OES, GSP_RGB565_OES, false);
    gfxSet3D(true);
    consoleInit(GFX_BOTTOM, nullptr);
    std::printf("\x1b[2;2HCitroGX  /  Night train\n\n");
    bool pass = true;
    const auto test = [&](const char* name, bool ok) {
        std::printf(" %-24s %s\n", name, ok ? "PASS" : "FAIL");
        pass &= ok;
    };
    test("Native calls and clocks", snes_test::nativeCode());
    test("Video memory and DMA", snes_test::video());
    test("Planar tiles and OAM", testSnesTiles());
    test("Bitmaps and text", testSnesBitmap());
    test("Windows and effects", testSnesEffects());
    test("Scanline scroll", snes_test::layers());
    test("Projection and clipping", testSnesMath());
    test("Span and line coverage", testSnesSpans());
    const bool sent = scene.open() && scene.submit();
    test("PICA200 submission", sent);
    if (sent) {
        std::printf("\n");
        pass &= scene.compare(0);
        pass &= scene.compare(1);
    }
    std::printf("\n %s\n\n START  Exit\n", pass ? "All checks passed" : "Check failed");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        gspWaitForVBlank();
    }
    scene.close();
    gfxExit();
    return pass ? 0 : 1;
}
