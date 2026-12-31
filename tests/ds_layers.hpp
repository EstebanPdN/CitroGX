#ifndef CITROGX_TEST_DS_LAYERS_HPP
#define CITROGX_TEST_DS_LAYERS_HPP

#include <citrogx/ds/layers.hpp>

inline bool checkDsLayers() {
    namespace ds = citrogx::ds;
    // Cross each 2 KiB screen block boundary in a 64 x 64 map.
    if (ds::textEntryOffset(64, 31, 31) != 2046 || ds::textEntryOffset(64, 32, 0) != 2048 ||
        ds::textEntryOffset(64, 0, 32) != 4096 || ds::textEntryOffset(64, 32, 32) != 6144 ||
        ds::textEntryOffset(64, 63, 63) != 8190 || ds::textEntryOffset(64, 32, 32, true) != 4160) {
        return false;
    }
    if (ds::paletteArgb(0) != 0xff000000 || ds::paletteArgb(0x801f) != 0xffff0000 ||
        ds::paletteArgb(0x7c00) != 0xff0000ff || ds::paletteArgb(0x03e0) != 0xff00ff00 ||
        ds::paletteArgb(0x4210) != 0xff848484 || ds::paletteArgb(0xffff) != 0xffffffff ||
        ds::tilePaletteBase(0x5c2f, false, false) != 80 ||
        ds::tilePaletteBase(0x5c2f, true, false) != 0 ||
        ds::tilePaletteBase(0x5c2f, true, true) != 1280 || ds::paletteIndex(0x36, 6, false) != 6 ||
        ds::paletteIndex(0x36, 7, false) != 3 || ds::paletteIndex(0x36, 7, true) != 0x36) {
        return false;
    }
    constexpr ds::ObjectTiles linear{3, 4, false, true, 128};
    constexpr ds::ObjectTiles grid{3, 4, true, false, 128};
    if (linear.row(1) != 512 || linear.texel(9, 9) != 548 || linear.texel(10, 9) != 549 ||
        grid.row(1) != 1120 || grid.texel(9, 9) != 1193) {
        return false;
    }
    // An affine horizontal cell at (-1, -4) has a doubled bounding box.
    const auto object = ds::objectBounds(0x43fc, 0x81ff);
    const auto tall = ds::objectBounds(0x8000, 0xc000);
    if (!object.visible() || object.x != -1 || object.y != -4 || object.width != 64 ||
        object.height != 32 || object.cellWidth != 32 || object.cellHeight != 16 || tall.width != 32 ||
        tall.height != 64 || ds::objectBounds(0xc000, 0).visible() ||
        ds::objectBounds(0x200, 0).visible() || ds::objectBounds(192, 0).visible() ||
        !ds::objectBounds(191, 255).visible() || ds::objectBounds(0, 0x1f8).visible()) {
        return false;
    }
    // Hardware draws a box that crosses line 256 at the top, and never at both edges.
    for (unsigned y = 0; y < 256; ++y) {
        const auto twice = ds::objectBounds(0x300 | y, 0xc000), once = ds::objectBounds(y, 0xc000);
        if (twice.height != 128 || twice.y != (y > 128 ? int(y) - 256 : int(y)) ||
            once.height != 64 || once.y != (y > 192 ? int(y) - 256 : int(y))) {
            return false;
        }
    }
    using Placement = ds::OverlayPlacement;
    if (!ds::behindObject(2, 0, 1, 127) || !ds::behindObject(1, 7, 1, 6) ||
        ds::behindObject(1, 6, 1, 6) || ds::behindBackground(2, 2) ||
        ds::overlayPlacement(1, 2, 2, 3, true) != Placement::Above ||
        ds::overlayPlacement(2, 3, 0, 1, false) != Placement::Below ||
        ds::overlayPlacement(2, 3, 0, 1, true) != Placement::Separate ||
        ds::overlayPlacement(1, 3, 1, 2, false) != Placement::Separate || ds::blocksBlend(1, 1, 2) ||
        !ds::blocksBlend(1, 2, 2) || ds::blocksBlend(1, 3, 2)) {
        return false;
    }
    // Rotating about the centre maps pixel (9,6) to local texel (2,3)
    // in the 8 x 8 source. The cell starts at atlas coordinate (16,32).
    constexpr ds::Affine2D rotation{0, 256, -256, 0};
    const auto uv = rotation.objectUV(16, 16, 8, 8, 16, 32);
    const auto bg = ds::Affine2D{}.backgroundUV(-256, 512, 256, 256);
    if (uv[0] * 9.5 + uv[1] * 6.5 + uv[2] != 18 + 1.0 / 512 ||
        uv[3] * 9.5 + uv[4] * 6.5 + uv[5] != 35 + 1.0 / 512 || bg[0] != 1 || bg[1] != 0 || bg[3] != 0 ||
        bg[4] != 0.75f || bg[2] * 256 + 0.5f != -1 + 1.0f / 512 ||
        bg[5] * 256 + 0.5f != 2 + 1.0f / 512 ||
        rotation.backgroundUV(0, 0, 0, 256) != std::array<float, 6>{}) {
        return false;
    }
    constexpr ds::LayerEffects overlay{0x0148, 0x0c04};
    if (overlay.coverage(8, 1) != 64 || overlay.coverage(8, 16) != 255 ||
        overlay.coverage(1, 8) != 255 || overlay.coverage(8, 1, false) != 255 ||
        ds::LayerEffects{0x0148, 0x1008}.coverage(8, 1) != ds::LayerEffects::dualSource ||
        ds::LayerEffects{0x0148, 0x1000}.coverage(8, 1) != 0 ||
        ds::LayerEffects{0x0148, 0x1f00}.coverage(8, 1) != 0 ||
        ds::LayerEffects{0x0148, 0x001f}.coverage(8, 1) != 255 ||
        ds::LayerEffects{0x0081, 0, 24}.level() != 16 || ds::LayerEffects{0x00e1, 0, 7}.level() != -7 ||
        overlay.level() != 0) {
        return false;
    }
    return ds::weight8(0) == 0 && ds::weight8(8) == 128 && ds::weight8(19) == 255 &&
           ds::gpuToneChannel(255, -8) == 127 && ds::dsToneChannel(255, -8) == 130 &&
           ds::gpuToneChannel(0, 16) == 255 && ds::dsToneChannel(0, 16) == 255 &&
           ds::gpuToneChannel(121, 0) == 121 && ds::dsToneChannel(121, 0) == 121;
}

#endif

#include <citrogx/ds/text.hpp>
inline bool checkDsText() {
    using namespace citrogx::ds;
    std::uint8_t tiles[96]{};
    std::uint16_t cells[32]{};
    tiles[32] = 0x33;
    tiles[33] = 0x04;
    std::memset(tiles + 64, 0x55, 32);
    cells[0] = 0xac01; // bank 10, flip both axes
    cells[1] = 0x2002;
    TextPlane p{cells, 1, tiles, 3, 7, 0};
    int expected[4][5] = {
        {254, 7, 1, 1, 164}, {-1, 7, 2, 1, 163}, {255, 7, 2, 1, 163}, {1, 0, 8, 8, 37}};
    int n = 0;
    const auto check = [&](int x, int y, int w, int h, unsigned ink) {
        if (n >= 4) {
            return false;
        }
        auto* e = expected[n++];
        return x == e[0] && y == e[1] && w == e[2] && h == e[3] && int(ink) == e[4];
    };
    if (!textRectangles(p, check) || n != 4) {
        return false;
    }
    auto refuse = [](int, int, int, int, unsigned) { return false; };
    if (textRectangles(p, refuse)) {
        return false;
    }
    p.scrollY = 8;
    if (!textRectangles(p, refuse)) {
        return false;
    }
    p.scrollY = 0;
    cells[0] = 3;
    return !textRectangles(p, [](int, int, int, int, unsigned) { return true; });
}

inline bool checkDsText8() {
    using namespace citrogx::ds;
    std::uint8_t tiles[128]{};
    std::uint16_t cells[32]{};
    TextPlane p{cells, 1, tiles, 2, 3, 0, true};
    std::memset(tiles + 64, 203, 64);
    for (auto& c : cells) {
        c = 0xf001;
    }
    unsigned count = 0;
    auto emit = [&](int x, int y, int width, int height, unsigned ink) {
        ++count;
        return !x && !y && width == 256 && height == 8 && ink == 203;
    };
    if (!textRectangles(p, emit) || count != 1) {
        return false;
    }
    for (auto& c : cells) {
        c = 0;
    }
    cells[0] = cells[1] = 0x1001;
    p.scrollX = 13;
    count = 0;
    if (!textRectangles(p,
                        [&](int x, int y, int width, int height, unsigned ink) {
                            ++count;
                            return !y && height == 8 && ink == 203 &&
                                   ((x == 243 && width == 13) || (x == 0 && width == 3));
                        }) ||
        count != 2) {
        return false;
    }
    std::memset(tiles + 64, 0, 64);
    tiles[64 + 63] = 193;
    cells[0] = 0xfc01;
    cells[1] = 0;
    p.scrollX = 0;
    count = 0;
    return textRectangles(p,
                          [&](int x, int y, int w, int h, unsigned ink) {
                              ++count;
                              return !x && !y && w == 1 && h == 1 && ink == 193;
                          }) &&
           count == 1;
}
