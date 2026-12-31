#pragma once
#include <citrogx/canvas.h>

// Five rows of three bits. Keep the status display independent of font assets.
inline bool pixelText(float x, float y, float size, const char* s, uint32_t color) {
    static constexpr uint16_t glyphs[] = {
        025755, 065656, 074447, 065556, 074747, 074744, 074557, 055755, 072227,
        011157, 055655, 044447, 057555, 075555, 075557, 075744, 075577, 075655,
        074717, 072222, 055557, 055552, 055575, 055255, 055222, 071247,
    };
    for (; *s; ++s, x += 4 * size) {
        if (*s < 'A' || *s > 'Z') {
            continue;
        }
        const unsigned bits = glyphs[*s - 'A'];
        for (unsigned i = 0; i < 15; ++i) {
            if ((bits & (1u << (14 - i))) &&
                !cgxCanvasQuad(nullptr, {}, {x + (i % 3) * size, y + (i / 3) * size, size, size}, false,
                               false, color)) {
                return false;
            }
        }
    }
    return true;
}
