// Two PICA200 passes for a retained map. Layer 0 contains the visible terrain.
// The port sets the camera before each pass and owns visibility and clipping.
#ifndef CITROGX_DOOM_AUTOMAP_HPP
#define CITROGX_DOOM_AUTOMAP_HPP

#include "citrogx/hand.hpp"

namespace citrogx::doom {

struct CellMap {
    unsigned width, height;
    constexpr bool valid() const {
        return width && height && width <= kSilhouetteSize && height <= kSilhouetteSize;
    }

    // Call between beginLayer(1) and picture() with a 128 x 128 top-left
    // pixel camera. Keep the resulting layer until the next terrain change.
    bool resolveColumns() const {
        if (!valid()) {
            return false;
        }
        auto* v = strips(0, width);
        if (!v) {
            return false;
        }
        const float h = float(height), t = 1 - h / kSilhouetteSize;
        for (unsigned i = 0; i < width; ++i, v += 4) {
            const float x = float(i), s = (x + .5f) / kSilhouetteSize;
            v[0] = {x, 0, -.5f, s, 1, {}};
            v[1] = {x + 1, 0, -.5f, s, 1, {}};
            v[2] = {x + 1, h, -.5f, s, t, {}};
            v[3] = {x, h, -.5f, s, t, {}};
        }
        return true;
    }

    // Use a top-left pixel camera on the output LCD. Sample the center of
    // each row, including on an emulator with a larger internal target.
    bool drawRows(float x, float y, unsigned scale) const {
        if (!valid() || !scale) {
            return false;
        }
        auto* v = strips(1, height);
        if (!v) {
            return false;
        }
        const float right = x + float(width) * scale, s = float(width) / kSilhouetteSize;
        for (unsigned i = 0; i < height; ++i, v += 4) {
            const float t = 1 - (float(i) + .5f) / kSilhouetteSize;
            const float top = y + float(i) * scale, bottom = top + scale;
            v[0] = {x, top, -.5f, 0, t, {}};
            v[1] = {right, top, -.5f, s, t, {}};
            v[2] = {right, bottom, -.5f, s, t, {}};
            v[3] = {x, bottom, -.5f, 0, t, {}};
        }
        return true;
    }

private:
    static Vertex* strips(unsigned layer, unsigned count) {
        static constexpr auto look = hand::look({{hand::keep(hand::Image0), hand::keep(hand::Fixed),
                                                   hand::Full}});
        auto s = hand::surface(look, hand::pixels(hand::Opaque, hand::Opaque, hand::NoDepth));
        s.image[0] = layerImage(layer);
        const auto* saved = s.image[0] ? keepSurface(s) : nullptr;
        return saved ? quads(saved, eye(), count) : nullptr;
    }
};

} // namespace citrogx::doom
#endif
