// What the game drew in one step: a list of entries and the memory they point to.
#ifndef CITROGX_RECORD_HPP
#define CITROGX_RECORD_HPP

#include "citrogx/n64.hpp"
#include "citrogx/post.hpp"
#include "citrogx/render.hpp"

#include <utility>

namespace citrogx {

enum class Kind : std::uint8_t {
    Camera,
    Viewport,
    Scissor,
    Mesh,
    Copies,
    Batch,
    Copy,
    Read,
    Silhouette,
    Mist,
    Post,
    Clear,
    Top,
    Bottom,
    N64
};

struct Entry {
    Entry* next;
    Kind kind;
};
struct Eye { // A camera now and one step ago
    Matrix view, before;
    float projection[4][4], projectionBefore[4][4];
    bool moves; // The two belong together
    bool flat;
};
struct CameraEntry : Entry {
    const Eye* eye;
};
struct ViewportEntry : Entry {
    float x, y, width, height;
};
struct ScissorEntry : Entry {
    std::int16_t x, y, width, height;
};
struct MeshEntry : Entry {
    std::uint16_t shape;
    const Surface* surface;
    const Pose* pose;
    const native::Model* model;
    const void* vertices; // Optional replacement vertex buffer.
};
struct BatchEntry : Entry {
    std::uint8_t stride;
    Primitive primitive;
    std::uint16_t flags;
    const Surface* surface;
    const Pose* pose;
    const void* vertices;
    const std::uint16_t* indices; // Null: the vertices one after the other
    std::uint32_t count;
};

struct CopyEntry : Entry {
    Copy copy;
    bool keep;
    mutable bool looked, shown; // The painter tracks later reads.
    float x, y, width, height;
};
constexpr std::uint16_t kWholePicture =
    0xFFFF;                // As columns: the picture as it lies, for the GPU to show (keepPicture)
struct ReadEntry : Entry { // A color read or a range of depth columns.
    void* to;
    std::uint16_t first, columns;
};
constexpr unsigned kLayerCell = kSilhouettes + 1;
struct SilhouetteEntry : Entry {
    std::uint8_t number;
}; // kSilhouettes: back to the picture
struct PostEntry : Entry {
    Post settings;
};
struct ClearEntry : Entry { // Color, far depth and no marks, for the whole screen.
    std::uint32_t rgba;
};

struct N64Entry : Entry { // A list of the pack, or one material with vertices of the game.
    const n64::Bank* bank;
    const N64State* state;
    const Pose* pose;
    const N64List* list;
    const N64Material* material;
    const N64Vertex* vertices;
    const std::uint16_t* indices; // Null for quads.
    std::uint32_t count;
    const native::Image* image;   // Optional replacement for the image of the material.
};

class Record {
public:
    void place(void* memory, std::size_t size) {
        base_ = static_cast<std::uint8_t*>(memory);
        end_ = base_ + size;
        empty();
    }
    void empty() {
        low_ = base_;
        high_ = end_;
        first = nullptr;
        last_ = &first;
        lastN64State = nullptr;
        lost = 0;
        firstPicture = pictures = 0;
        clear = bottomClear = 0;
        questions = 0;
        lower = nullptr;
        otherLast_ = &lower;
        lowerClear = 0;
        drawsLower = keepsUpper = isLower_ = false;
        offscreen = false;
        plane = nullptr;
    }
    // Records grow from the low end, vertices for the GPU from the high end.
    void* bytes(std::size_t size) {
        if (!size || size > SIZE_MAX - 7) {
            ++lost;
            return nullptr;
        }
        size = (size + 7) & ~std::size_t(7);
        if (size > std::size_t(high_ - low_)) {
            ++lost;
            return nullptr;
        }
        void* p = low_;
        low_ += size;
        return p;
    }
    void* vertexBytes(std::size_t size) {
        if (!size || size > SIZE_MAX - 31) {
            ++lost;
            return nullptr;
        }
        size = (size + 31) & ~std::size_t(31);
        if (size > std::size_t(high_ - low_)) {
            ++lost;
            return nullptr;
        }
        high_ -= size;
        return high_;
    }
    template <class E> E* add(Kind kind) {
        auto* e = static_cast<E*>(bytes(sizeof(E)));
        if (!e) {
            return nullptr;
        }
        e->next = nullptr;
        e->kind = kind;
        *last_ = e;
        last_ = &e->next;
        return e;
    }
    // Select the entries of one screen. New entries go to its end.
    void select(bool lowerScreen) {
        if (lowerScreen != isLower_) {
            std::swap(last_, otherLast_);
            isLower_ = lowerScreen;
        }
    }
    bool isLower() const { return isLower_; }
    bool isLast(const Entry* e) const { return last_ == &e->next; }
    // Both screens at one moment. A rewind drops the later entries of both and selects the same screen.
    struct Mark {
        Entry **last, **otherLast;
        bool drawsLower, isLower;
    };
    Mark mark() const { return {last_, otherLast_, drawsLower, isLower_}; }
    void rewind(const Mark& m) {
        *m.last = *m.otherLast = nullptr;
        last_ = m.last;
        otherLast_ = m.otherLast;
        drawsLower = m.drawsLower;
        isLower_ = m.isLower;
    }
    const std::uint8_t* vertexStart() const { return high_; }
    std::size_t vertexSize() const { return std::size_t(end_ - high_); }
    std::size_t recordSize() const { return std::size_t(low_ - base_); }

    const N64State* lastN64State{}; // Belongs to this step only.
    Entry* first{};
    std::uint32_t clear{}, bottomClear{};
    Entry* lower{}; // The entries of the lower screen.
    std::uint32_t lowerClear{};
    bool drawsLower{}, keepsUpper{};
    unsigned lost{};
    unsigned firstPicture{}, pictures{};
    bool offscreen{};
    void* plane{}; // The builder can tile these rows in place.
    unsigned firstRow{}, rows{};
    unsigned firstQuestion{}, questions{}; // About the depth of the finished picture

private:
    std::uint8_t *base_{}, *end_{}, *low_{}, *high_{};
    Entry **last_{}, **otherLast_{};
    bool isLower_{};
};

} // namespace citrogx

#endif // CITROGX_RECORD_HPP
