// What the game drew in one step: a list of entries and the memory they point to.
#ifndef WW_RENDER_RECORD_HPP
#define WW_RENDER_RECORD_HPP

#include "render/render.hpp"

namespace render {

enum class Kind : std::uint8_t { Camera, Viewport, Scissor, Mesh, Copies, Batch, Copy, Read, Silhouette, Mist, Brighten };

struct Entry {
    Entry* next;
    Kind kind;
};
struct Eye {                         // A camera now and one step ago
    Matrix view, before;
    float projection[4][4], projectionBefore[4][4];
    bool moves;                      // The two belong together
    bool flat;
};
struct CameraEntry : Entry { const Eye* eye; };
struct ViewportEntry : Entry { float x, y, width, height; };
struct ScissorEntry : Entry { std::int16_t x, y, width, height; };
struct MeshEntry : Entry {
    bool actor;
    std::uint16_t shape;
    const Surface* surface;
    const Pose* pose;
    const native::Model* model;
};
struct BatchEntry : Entry {
    std::uint8_t stride;
    Primitive primitive;
    std::uint16_t flags;
    const Surface* surface;
    const Pose* pose;
    const void* vertices;
    const std::uint16_t* indices;    // Null: the vertices one after the other
    const Behind* behind;            // Null: it lies where it is drawn
    std::uint32_t count;
};

struct CopyEntry : Entry {
    Copy copy;
    bool keep;
    mutable bool looked, shown;      // The painter's: whether something after it shows it
    float x, y, width, height;
};
struct ReadEntry : Entry {            // The picture; with columns: these of the depth buffer
    void* to;
    std::uint16_t first, columns;
};
struct BrightenEntry : Entry { bool glow; };
struct SilhouetteEntry : Entry { std::uint8_t number; }; // kSilhouettes: back to the picture

class Veil;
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
        aside_ = nullptr;
        asideLast_ = nullptr;
        lost = 0;
        clear = 0;
        questions = 0;
        hd = {};
        jointBounds = false;
        faceCulling = softIndoors = true;
        veil[0] = veil[1] = nullptr;
    }
    // Records grow from the low end, vertices for the GPU from the high end.
    void* bytes(std::size_t size) {
        if (!size || size > SIZE_MAX - 7) { ++lost; return nullptr; }
        size = (size + 7) & ~std::size_t(7);
        if (size > std::size_t(high_ - low_)) { ++lost; return nullptr; }
        void* p = low_;
        low_ += size;
        return p;
    }
    void* vertexBytes(std::size_t size) {
        if (!size || size > SIZE_MAX - 31) { ++lost; return nullptr; }
        size = (size + 31) & ~std::size_t(31); // Whole cache lines
        if (size > std::size_t(high_ - low_)) { ++lost; return nullptr; }
        high_ -= size;
        return high_;
    }
    template <class E> E* add(Kind kind, bool aside = false) {
        auto* e = static_cast<E*>(bytes(sizeof(E)));
        if (!e) return nullptr;
        e->next = nullptr;
        e->kind = kind;
        Entry**& last = aside && asideLast_ ? asideLast_ : last_;
        *last = e;
        last = &e->next;
        return e;
    }
    // Between these two, what is added `aside` waits, and then follows all the rest.
    void setAside() { if (!asideLast_) aside_ = nullptr, asideLast_ = &aside_; }
    void takeAside() {
        if (asideLast_ && aside_) *last_ = aside_, last_ = asideLast_;
        aside_ = nullptr, asideLast_ = nullptr;
    }
    bool isLast(const Entry* e) const { return last_ == &e->next; }
    const std::uint8_t* vertexStart() const { return high_; }
    std::size_t vertexSize() const { return std::size_t(end_ - high_); }
    std::size_t recordSize() const { return std::size_t(low_ - base_); }

    // Builder-only memory, exclusively after the game hands over this
    // record. A separate walk for each picture must not reuse the first
    // picture's indices while they are still in flight.
    std::uint8_t* spare(unsigned part, unsigned parts, std::size_t& available) const {
        const auto start=(reinterpret_cast<std::uintptr_t>(low_)+31)&~std::uintptr_t(31);
        const auto end=reinterpret_cast<std::uintptr_t>(high_)&~std::uintptr_t(31);
        available=(end>start && part<parts) ? ((end-start)/parts)&~std::size_t(31) : 0;
        return available ? reinterpret_cast<std::uint8_t*>(start)+part*available : nullptr;
    }

    Entry* first{};
    std::uint32_t clear{};
    unsigned lost{};
    unsigned firstPicture{}, pictures{};
    const Veil* veil[2]{};           // What the scenery hides from the scene's eye, now and a step ago; null: unknown
    bool jointBounds{}, faceCulling{true}, softIndoors{true};
    Hd hd{};                         // Gain 0: the picture of the GameCube
    unsigned firstQuestion{}, questions{}; // About the depth of the finished picture

private:
    std::uint8_t *base_{}, *end_{}, *low_{}, *high_{};
    Entry** last_{};
    Entry* aside_{};
    Entry** asideLast_{};            // Null: nothing waits
};

} // namespace render

#endif // WW_RENDER_RECORD_HPP
