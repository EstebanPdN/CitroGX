// Soft edges for the shadows in a map of the sun.
//
// The PICA blends no more than from one pixel of a map to the next: an edge that runs aslant had steps. The Wii U makes
// the shadows soft in the picture: an edge fades over a twentieth of the picture's height, 7 units of a floor right under
// the eye, 19 at Link and more the farther away it is. A map has one width for all: that of the places where it is read.
//
// Our map gets that when it is drawn, once. A pixel of it holds how far from the sun something is, and what light is left
// for all that lies in front of that. Around an outline each pixel gets the share of a disc that is not covered:
//     beside something    what lies there loses a part.
//     at the rim of what is higher than a table (a roof, a window, a grating, a pillar)     the pixel shows what lies
//                         behind it, and a part of the light: the edge is where it belongs, and as wide on both sides.
//     beside low things   these keep their rim, or a table would have a dark edge. All of the light goes on the outer
//                         side instead, where the edge is half as wide.
//     narrow things       bars and leaves have no top on which a dark rim would be seen: they are like what stands clear,
//                         however low they are, and what lies beside them loses their own share, not twice as much.
// Whether one pixel is in front of another is told by their surfaces, each carried on to the place of the other: a wall
// that rises from a floor, the ridge of a roof and a post whose side is nearly along the light are no edges, however steep
// they are. By their distance alone the sides of posts had teeth, and low things the narrowest of edges.
#ifndef WW_RENDER_SHADOW_SOFTEN_HPP
#define WW_RENDER_SHADOW_SOFTEN_HPP

#include <iterator>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace render::shadow {

class Soften {
public:
    static constexpr unsigned kSide = 512, kStrips = kSide / 8, kStrip = 8 * kSide; // Pixels; strips of tiles
    static constexpr std::int32_t kNothing = 0xFFFFFF;
    static constexpr float kSoft = 13.5f; // Half of the width of an edge, in the world: a grating there shows its holes at Link
    static constexpr float kLeast = 2.8f; // The same in pixels, or the edge has teeth. The widest maps are read far away
    static constexpr float softOf(float pixel) { return std::max(kSoft, kLeast * pixel); }
    static constexpr float kThin = 14;   // A bar is no wider: posts and chair legs are
    static constexpr int kMost = 4;      // The same in pixels, at most: a pixel and what is narrow there lie in line_

    // `deep`: half of the depth of the map in the world; `pixel`: how wide one is there. `height`: what a pixel to the
    // right, one line further down and the whole depth add to the height of the first pixel, over the lowest rim that may
    // be lost.
    void begin(float deep, float pixel, const float (&height)[4]) { begin(deep, pixel, height, softOf(pixel)); }
    void begin(float deep, float pixel, const float (&height)[4], float soft) {
        std::copy(height, height + 4, height_), height_[3] /= float(kNothing);
        const float unit = float(kNothing) / (2 * deep);
        beside_ = std::int32_t(std::max(25.f, 4 * pixel) * unit), wide_ = std::max<std::int32_t>(std::int32_t(20 * unit), 1), rim_ = std::int32_t(140 * unit), steep_ = std::int32_t(6 * pixel * unit);
        // The half of a disc; the other half lies opposite. All of its pixels, those at its rim by the part that is inside:
        // with every second one, bars and leaves left a pattern like a chessboard on the floor.
        const float half = std::clamp(soft / pixel, 1.f, kMost - .5f);
        pairs_ = 0, all_ = kWhole, least_ = beside_ + std::int32_t(pixel * unit);
        for (int y = 0; y <= kMost; ++y)
            for (int x = y ? -kMost : 1; x <= kMost; ++x)
                if (const int share = int(kWhole * std::clamp(half + .5f - std::sqrt(float(x * x + y * y)), 0.f, 1.f) + .5f); share > 0)
                    pair_[pairs_++] = {y * int(kLine) + x, x, y, share}, all_ += 2 * share;
        thin_ = std::clamp(int(kThin / pixel + .5f), 1, 5);
        next_ = 0;
    }
    bool done() const { return next_ == kStrips; }
    unsigned at() const { return next_; }
    unsigned pairs() const { return pairs_; }

    // The next strip of a map, whose pixels lie as the GPU left them. `highFirst`: which byte has the coarse steps.
    void strip(std::uint32_t* map, bool highFirst) {
        if (highFirst) strip_<true>(map + next_ * kStrip);
        else strip_<false>(map + next_ * kStrip);
        ++next_;
    }

    // Where the coarse steps of the depth are: the GPU's own order is not the emulator's. -1: this strip does not tell.
    static int order(const std::uint32_t* strip) {
        unsigned low = 0, high = 0;
        for (unsigned i = 1; i < kStrip; ++i) {
            const std::uint32_t a = strip[i - 1] & kNothing, b = strip[i] & kNothing;
            if (a == kNothing || b == kNothing) continue;
            low += (a & 255) != (b & 255), high += (a >> 16) != (b >> 16);
        }
        return low + high < 64 || (low < 2 * high && high < 2 * low) ? -1 : low < high;
    }

private:
    static constexpr unsigned kTiles = kSide / 8, kPad = 8, kLine = kSide + 2 * kPad; // Beside the lines there is nothing
    static constexpr unsigned kPairs = 40;
    static constexpr int kWhole = 16;    // A whole pixel of the disc

    template <bool kHighFirst> static std::int32_t depth(std::uint32_t p) { return std::int32_t(kHighFirst ? __builtin_bswap32(p) >> 8 : p & kNothing); }
    template <bool kHighFirst> static std::uint32_t pixel(std::int32_t d, unsigned light) {
        return (kHighFirst ? __builtin_bswap32(std::uint32_t(d) << 8) : std::uint32_t(d)) | light << 24;
    }
    static constexpr unsigned place(unsigned x, unsigned y) {
        constexpr auto spread = [](unsigned v) { return (v & 1) | (v & 2) << 1 | (v & 4) << 2; };
        return (x >> 3) * 64 + (spread(x & 7) | spread(y & 7) << 1);
    }
    std::int32_t* line(int y) { return line_ + (y + 8) * int(kLine) + kPad; } // From -8 to 15; the strip's own are 0 to 7

    template <bool kHighFirst> void load(const std::uint32_t* p, int to) {
        for (unsigned y = 0; y < 8; ++y) {
            std::int32_t* const l = line(to + int(y));
            for (unsigned x = 0; x < kSide; x += 8) {
                const std::uint32_t* const tile = p + place(x, y);
                l[x] = depth<kHighFirst>(tile[0]), l[x + 1] = depth<kHighFirst>(tile[1]), l[x + 2] = depth<kHighFirst>(tile[4]), l[x + 3] = depth<kHighFirst>(tile[5]);
                l[x + 4] = depth<kHighFirst>(tile[16]), l[x + 5] = depth<kHighFirst>(tile[17]), l[x + 6] = depth<kHighFirst>(tile[20]), l[x + 7] = depth<kHighFirst>(tile[21]);
            }
        }
    }
    // Which tiles of a strip have an edge, by these lines of it.
    void edges(int from, int to, bool (&edge)[kTiles + 2]) {
        for (int y = from; y < to; ++y) {
            const std::int32_t* const l = line(y);
            for (unsigned tile = 0; tile < kTiles; ++tile) {
                if (edge[tile + 1]) continue;
                const std::int32_t* const c = l + 8 * tile;
                bool any = false;
                for (int x = 0; x < 8; ++x) {
                    const auto by = [z = c[x]](std::int32_t d) { return d == kNothing ? 0 : d - z; };
                    const std::int32_t across = by(c[x - 1]) + by(c[x + 1]), along = by(c[x - int(kLine)]) + by(c[x + int(kLine)]);
                    any |= c[x] != kNothing && ((across > least_) | (-across > least_) | (along > least_) | (-along > least_));
                }
                edge[tile + 1] = any;
            }
        }
    }

    template <bool kHighFirst> void strip_(std::uint32_t* p) {
        if (!next_) {
            std::fill(std::begin(line_), std::end(line_), kNothing);
            std::memset(edge_, 0, sizeof edge_);
            std::memset(narrow_, 0, sizeof narrow_);
            load<kHighFirst>(p, 0);
        } else {
            std::memmove(line_, line_ + 8 * kLine, 16 * kLine * sizeof *line_);
            std::memmove(narrow_, narrow_ + 8 * kLine, 8 * kLine);
            std::memmove(edge_[0], edge_[1], 2 * sizeof edge_[0]);
            std::memset(edge_[2], 0, sizeof edge_[2]);
        }
        if (next_ + 1 < kStrips) load<kHighFirst>(p + kStrip, 8);
        else std::fill(line(8) - kPad, line(16) - kPad, kNothing);
        if (!next_) edges(0, 7, edge_[1]);
        edges(7, 8, edge_[1]), edges(8, 15, edge_[2]);
        for (unsigned y = next_ ? 7 : 4; y < 15; ++y) {         // Its lines 3 to 10; those from -4 to 2 are known
            std::uint8_t* const flags = narrow_ + y * kLine;
            std::memset(flags, 0, kLine);
            const int row = int(y) - 4;                         // Of a disc no more than three lines lie beside a pixel
            for (unsigned tile = 0; tile < kTiles; ++tile) {
                const auto& e = edge_[row < 8 ? 1 : 2];
                if (e[tile] | e[tile + 1] | e[tile + 2] | edge_[row < 4 ? 0 : row < 8 ? 2 : 1][tile + 1])
                    for (unsigned x = 8 * tile; x < 8 * tile + 8; ++x) flags[kPad + x] = narrow(line(row) + x);
            }
        }
        for (unsigned tile = 0; tile < kTiles; ++tile) {
            bool any = false;
            for (const auto& e : edge_) any |= e[tile] | e[tile + 1] | e[tile + 2];
            if (!any) continue;
            for (unsigned y = 0; y < 8; ++y)
                for (unsigned x = 8 * tile; x < 8 * tile + 8; ++x) one<kHighFirst>(p[place(x, y)], line(int(y)) + x, narrow_ + (y + 4) * kLine + kPad + x, x, y);
        }
    }

    // How the surface at a pixel goes on: the flatter one of its two sides, or an outline would count as a slope.
    struct Slope { std::int32_t x, y; };
    std::int32_t flatter(std::int32_t before, std::int32_t here, std::int32_t after) const {
        if (before == kNothing) before = here;
        if (after == kNothing) after = here;
        const std::int32_t a = here - before, b = after - here, less = std::abs(a) < std::abs(b) ? a : b;
        return std::abs(less) < steep_ ? less : 0; // Else both are outlines
    }
    Slope slope(const std::int32_t* at) const { return {flatter(at[-1], *at, at[1]), flatter(at[-int(kLine)], *at, at[kLine])}; }

    // Whether what is here ends soon on both sides, on two of four lines through it: a bar does, and where two bars meet.
    bool narrow(const std::int32_t* at) const {
        if (*at == kNothing) return false;
        const auto far = [this, z = *at](std::int32_t d) { return d != kNothing && d - z > rim_; };
        unsigned lines = 0;
        for (const int step : {1, int(kLine), int(kLine) + 1, int(kLine) - 1}) {
            int left = thin_, ahead = 0;
            while (left && !far(at[(ahead + 1) * step])) ++ahead, --left;
            if (!left) continue;
            for (int back = 1; left; ++back, --left)
                if (far(at[-back * step])) { ++lines; break; }
        }
        return lines >= 2;
    }

    template <bool kHighFirst> void one(std::uint32_t& p, const std::int32_t* at, const std::uint8_t* thin, unsigned x, unsigned y) const {
        const std::int32_t z = *at;
        if (z == kNothing) return;
        const Slope own = slope(at);
        std::int32_t lost = 0, bars = 0, far = z, near = z;
        for (unsigned n = 0; n < pairs_; ++n) {
            const Sample& s = pair_[n];
            const std::int32_t on = own.x * s.x + own.y * s.y;
            for (int side = 1; side >= -1; side -= 2) {
                const std::int32_t* const other = at + side * s.at;
                const std::int32_t a = *other;
                if (a == kNothing) continue; // Outside of a room there is nothing. Its walls let the light in: where the floor ends there is no rim
                const std::int32_t d = z + side * on - a; // So much nearer to the sun than this surface is there
                if (-d > rim_) far = std::max(far, a);
                else if (d > beside_) {
                    const Slope its = slope(other);
                    const std::int32_t both = std::min(d, z - a + side * (its.x * s.x + its.y * s.y)) - beside_;
                    if (both <= 0) continue;
                    if (thin[side * s.at]) bars += std::min(both, wide_) * s.share;
                    else lost += std::min(both, wide_) * s.share, near = std::min(near, a);
                }
            }
        }
        const auto over = [&](std::int32_t d) { return height_[0] + height_[1] * float(x) + height_[2] * float(8 * next_ + y) + height_[3] * float(d); };
        // The faces of a post that is wider than a bar show what it is: dark teeth ran along them. A bar need only be
        // higher than a grating underfoot.
        const float up = far != z ? over(z) : 0;
        if (far != z && (up > 0 || (*thin && up > -160))) {
            const std::int32_t middle = z + (far - z) / 2;
            int covered = kWhole;
            for (unsigned n = 0; n < pairs_; ++n) covered += ((at[pair_[n].at] < middle) + (at[-pair_[n].at] < middle)) * pair_[n].share;
            const float part = float(covered) / float(all_) * (*thin ? 1 : 2 - std::clamp(up / 100, 0.f, 1.f));
            if (covered < all_) p = pixel<kHighFirst>(far, std::uint32_t(255 * (1 - std::min(part, 1.f)) + .5f));
        } else if (lost | bars) {
            // From the shadow of low things to that of high ones, over a person's height
            const float high = lost ? std::clamp(over(near) / 100, 0.f, 1.f) : 1;
            const float part = (float(lost) * (2 - high) + float(bars)) / (float(wide_) * float(all_));
            p = (p & kNothing) | std::uint32_t(255 * (1 - std::min(part, 1.f)) + .5f) << 24;
        }
    }

    float height_[4]{};
    std::int32_t beside_{}, least_{}, wide_{}, rim_{}, steep_{};
    unsigned next_{kStrips}, pairs_{};
    int all_{}, thin_{};                 // The whole disc; how many pixels wide a bar is at most
    struct Sample { std::int32_t at, x, y, share; } pair_[kPairs];
    bool edge_[3][kTiles + 2];           // Of the strip before, this one and the next; one more tile at both ends
    std::uint8_t narrow_[16 * kLine];    // Bars and leaves, from four lines before this strip to four after it
    std::int32_t line_[24 * kLine];
};

} // namespace render::shadow

#endif // WW_RENDER_SHADOW_SOFTEN_HPP
