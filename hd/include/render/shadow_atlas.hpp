#pragma once
#include "render/render.hpp"

namespace render::atlas {
// A tile number travels with its camera in the recorded command list.
// The close depth image occupies the opposite half of the large RGBA4 atlas.
struct Tile { unsigned x, y, w, h; };
constexpr unsigned large = 16;
// In GC mode both halves are available. The number encodes the tile's
// position as well as its size, so the second picture needs no game state.
constexpr unsigned gcLarge = 32, gcSmall = 48;
constexpr Tile tile(unsigned n) {
    if (n >= gcSmall) return {((n-gcSmall)%4)*128, ((n-gcSmall)/4)*128, 128, 128};
    if (n >= gcLarge) return {((n-gcLarge)%2)*256, ((n-gcLarge)/2)*256, 256, 256};
    if (n < large) return {(n&1)*128,(n>>1)*128,128,128};
    n -= large;
    if (n < 2) return {n*256,0,256,256};
    if (n < 6) return {256+((n-2)&1)*128,((n-2)>>1)*128,128,128};
    return {384+(n-6)*64,128,64,128};
}
constexpr unsigned slot(unsigned rank, unsigned active) {
    if (!rank || active <= 2) return large+rank;
    return large+rank+1+(active==6 && rank>=4 ? 1 : 0);
}
constexpr unsigned caster(unsigned rank, unsigned active, bool wide, bool sunny) {
    if (sunny) return wide ? slot(rank,active) : rank;
    if (!wide) {
        if (active <= 2) return gcLarge + 2*rank;
        if (active <= 5) return rank ? 4 + rank-1 : gcLarge;
        return rank;
    }
    // A 256 square takes the space of four 128 squares. Leave one
    // small square for each remaining caster, packed from the bottom.
    const unsigned big = (16-active)/3;
    if (rank < big) return gcLarge + rank;
    constexpr unsigned bottom[]{15,14,11,10,13,12};
    return gcSmall + bottom[rank-big];
}

// Real shadow slots persist across frames. The HD reservation limits the
// number of tiles, not which slots can use them. Keep the same assignment
// for recording the silhouettes and for their floor marks.
inline unsigned assign(unsigned (&tiles)[kSilhouettes], unsigned (&order)[kSilhouettes],
                       unsigned drawn, unsigned player, bool wide, bool sunny) {
    const unsigned capacity = sunny ? kSunnySilhouettes : kSilhouettes;
    unsigned count = 0;
    for (unsigned i = 0; i < kSilhouettes; ++i) {
        tiles[i] = kSilhouettes;
        if (!(drawn & (1u << i))) continue;
        if (count < capacity) order[count++] = i;
        if (i != player) continue;
        // Swap with rank zero, displacing the last rank if already full.
        order[count - 1] = order[0];
        order[0] = i;
    }
    for (unsigned n = 0; n < count; ++n)
        tiles[order[n]] = caster(n, count, wide, sunny);
    return count;
}
inline Place uv(unsigned n, float s, float t) {
    const auto r = tile(n);
    return {(r.x+s*r.w)/silhouettes()->width, (r.y+(1-t)*r.h)/512.f};
}
}
