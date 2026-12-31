// Validate the shadow tiles independently of private game data.
#include "render/shadow_atlas.hpp"
#include <cassert>
#include <bit>
#include <initializer_list>

int main() {
    using namespace render::atlas;
    for (unsigned n=1; n<=render::kSunnySilhouettes; ++n) {
        for (unsigned i=0; i<n; ++i) {
            auto a=tile(slot(i,n));
            assert(a.w && a.h && a.x+a.w<=512 && a.y+a.h<=256);
            if (i==0 || n<=2) assert(a.w==256 && a.h==256);
            for (unsigned j=0;j<i;++j) {
                auto b=tile(slot(j,n));
                assert(a.x+a.w<=b.x || b.x+b.w<=a.x || a.y+a.h<=b.y || b.y+b.h<=a.y);
            }
        }
    }
    for (unsigned i=0; i<render::kSilhouettes; ++i) {
        auto a=tile(i);
        assert(a.x+a.w<=256 && a.y+a.h<=512 && a.w==128 && a.h==128);
    }
    for (unsigned width : {256u,512u}) {
        for (bool sun : {false,true}) {
            const unsigned height = sun ? (width == 512 ? 256 : 384) : 512;
            const unsigned limit = sun ? render::kSunnySilhouettes : render::kSilhouettes;
            constexpr unsigned slots = render::kSilhouettes;
            unsigned tiles[slots], order[slots];
            for (unsigned mask = 0; mask < (1u << slots); ++mask) {
                for (unsigned player = 0; player <= slots; ++player) {
                    const unsigned count = assign(tiles, order, mask, player, width == 512, sun);
                    const unsigned live = std::popcount(mask);
                    assert(count == (live < limit ? live : limit));
                    if (mask & (1u << player)) assert(order[0] == player);
                    unsigned seen = 0;
                    for (unsigned rank = 0; rank < count; ++rank) {
                        const unsigned i = order[rank];
                        assert(i < slots && (mask & (1u << i)) && !(seen & (1u << i)));
                        seen |= 1u << i;
                        assert(tiles[i] == caster(rank, count, width == 512, sun));
                    }
                    for (unsigned i = 0; i < slots; ++i)
                        assert((tiles[i] != slots) == bool(seen & (1u << i)));
                }
            }
            for (unsigned n=1; n<=limit; ++n) {
                for (unsigned i=0; i<n; ++i) {
                    const auto id = caster(i,n,width==512,sun);
                    assert(id!=render::kSilhouettes && id<=255);
                    const auto a = tile(id);
                    assert(a.w && a.h && a.x+a.w<=width && a.y+a.h<=height);
                    if (!sun && n<=width/128) assert(a.w==256 && a.h==256);
                    for (unsigned j=0; j<i; ++j) {
                        const auto b = tile(caster(j,n,width==512,sun));
                        assert(a.x+a.w<=b.x || b.x+b.w<=a.x || a.y+a.h<=b.y || b.y+b.h<=a.y);
                    }
                }
            }
        }
    }
}
