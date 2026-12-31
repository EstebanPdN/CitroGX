// Ordered 2D draws for a caller-owned GX queue. See docs/book/quads.md.
#pragma once

#include "citrogx/native_format.h"
#include <cstddef>
#include <cstdint>

namespace citrogx {

struct QuadVertex {
    float pos[3]; // Top-left pixel space. The third component is horizontal disparity.
    float texcoord[2], ptcoord[2];
    std::uint32_t color; // RGBA bytes.
};
static_assert(sizeof(QuadVertex) == 32);

struct QuadTexture {
    const void* data{}; // Cache-clean, tiled linear memory or VRAM.
    unsigned width{}, height{};
    native::PixelFormat format{};
    bool repeat{};
};

struct QuadView {
    void* target{}; // RGBA8 in VRAM, in physical orientation.
    unsigned width{}, height{};
    bool rotated{}; // Rotate for LCD presentation.
    bool replace{}; // Write RGBA directly instead of source-over.
    float sx{1}, sy{1}, tx{}, ty{}, eye{};
    unsigned left{}, bottom{}, right{}, top{}; // Half-open physical scissor. All zero disables.
};

struct QuadRect {
    unsigned x, y, width, height;
};

class QuadList {
public:
    QuadList() = default;
    QuadList(const QuadList&) = delete;
    QuadList& operator=(const QuadList&) = delete;

    // Call once with exclusive access to libctru GPUCMD. Release after the final GPU fence.
    bool open(unsigned capacity = 16384);
    void close();
    // The GPU must be idle before begin. Keep the command buffer and all inputs alive
    // through completion. Record and submit lists in order without other PICA draws.
    bool begin(std::uint32_t* buffer, std::size_t words);
    unsigned used() const { return used_; }
    unsigned available() const { return capacity_ - used_; }
    QuadVertex* vertices() const { return vertices_; }
    QuadVertex* reserve(unsigned count);
    // Use any reserved range, including a second draw with another eye.
    // No image selects vertex color. A mask interpolates image and vertex color
    // using its own coordinates and RGBA channels. No sorting or depth writes.
    bool draw(const QuadView& view, unsigned first, unsigned count, const QuadTexture* image = nullptr,
              const QuadTexture* mask = nullptr);
    // Two-pass pixel-center sampling of rendered textures. Both rectangles are
    // in top-left pixels. Supply an untransformed destination view and a separate
    // RGBA8 scratch texture in VRAM, at least dst.width by src.height.
    bool nearest(const QuadView& view, QuadRect dst, const QuadTexture& image, QuadRect src,
                 const QuadTexture& scratch);
    // Close the current segment. Flush both the segment and the used vertices
    // before running the queue. An empty segment has zero words.
    struct Segment {
        std::uint32_t* data;
        std::size_t words;
    };
    Segment split();
    std::size_t wordsUsed() const { return offset_; }

private:
    QuadVertex* vertices_{};
    std::uint16_t* indices_{};
    unsigned capacity_{}, used_{};
    std::uint32_t *buffer_{}, *upload_{};
    std::size_t limit_{}, offset_{}, start_{};
    unsigned uploadWords_{};
    void* target_{};
    unsigned width_{}, height_{};
};

} // namespace citrogx
