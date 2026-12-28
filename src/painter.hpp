// Convert a recorded frame to PICA200 command lists.
#ifndef CITROGX_PAINTER_HPP
#define CITROGX_PAINTER_HPP

#include "device.hpp"
#include "record.hpp"
#include "video.hpp"

#include <vector>

namespace citrogx {

// These resources must remain valid until the GPU completes the frame.
struct Fixed {
    std::vector<u32> program; // Upload commands for both vertex programs.
    u32 entry[2]{};           // Entry points for scene.v.pica and hand.v.pica.
    const native::Image* copies[device::kCopies]{};
    const native::Image* silhouettes{};
    const native::Image* mist{};
    const Vertex* screenQuad{};
    const native::Image* fogRamp{}; // Alpha increases from 0 to 1 along s.
    const native::Image* white{};
    const u16* quads{}; // Each quad uses indices 0, 1, 2, 0, 2, 3 relative to its first vertex.
};
constexpr unsigned kQuads = 4096;

unsigned crookedImages(); // Number of unaligned image references.

struct Count {
    unsigned draws{}, triangles{}, culled{}, words{};
    bool overflow{};
    unsigned parts{}; // Command lists in this frame.
    device::Part part[device::kMostParts]{};
};

class Painter {
public:
    explicit Painter(const Fixed& fixed) : fixed_(fixed), made_(kMade), state_(kMade) {}
    // Set halfway for interpolation. Set first for the first frame of the step.
    Count paint(const Record& record, bool halfway, bool first, Words& out);
    static constexpr unsigned kNotes = 2048;
    VideoMemory& video() { return video_; }
    const Entry** notes{}; // Optional source entry for each profiled draw.

private:
    static constexpr unsigned kMade = 4096; // Recompute excess matrices on demand.

    void start();
    void target(const device::Target& t);
    void eye(const Eye& e);
    void window(float x, float y, float width, float height);
    void clip(const ScissorEntry& e);
    const Entry* silhouette(const SilhouetteEntry& e);
    void copy(const CopyEntry& e);
    void surface(const Surface& s, const float* step, bool byHand); // UV scale for each input pair.
    void coordinatesByHand(const Surface& s, const float* step);
    void fog(const Surface& s, float* row) const;
    const native::Image& imageOf(const Surface& s, unsigned unit, bool ramp) const;
    void endList(unsigned copy, const ReadEntry* read = nullptr);
    void measured(const Surface& s, const Pose& pose, unsigned joint, const float* origin);
    void switches(bool uneven);
    void motion(float part);
    void image(unsigned unit, const native::Image& image, bool divided);
    void vertices(u32 at, u32 flags, unsigned stride); // Use a physical address.
    struct MeshPlace {
        u32 vertices, indices;
        bool valid() const;
    };
    MeshPlace placeOf(const native::Shape& s, const u8* base, const void* vertices = nullptr);
    void constants(u32 slots);
    void pixels(const Surface& s);
    Matrix inWorld(const Pose& pose, unsigned number) const;
    const Matrix* inFront(const Pose& pose, unsigned number, Matrix& spare, bool& uneven);
    void palette(const Matrix* const* m, unsigned count);
    void indexed(u32 at, u32 count, bool strip);
    void arrays(unsigned primitive, u32 count);
    void mesh(const MeshEntry& e);
    void copies(const MeshEntry& e);
    void batch(const BatchEntry& e);
    void mist(const BatchEntry& e);
    void mistQuad(const Surface& s);
    void sendProjection();
    void uniforms(unsigned first, unsigned count, const float (*values)[4]);
    void clipSides();
    float side_[4]{1, 1, 1, 1};
    void planesOf(const Matrix& pose, float (&planes)[6][4]) const;
    void set(unsigned r, u32 value, u32& kept, unsigned mask = 15) {
        if (kept == value) {
            return;
        }
        kept = value;
        w_->one(r, value, mask);
    }

    const Fixed& fixed_;
    VideoMemory video_;
    Words* w_{};
    Count count_{};
    bool halfway_{}, first_{};

    // Active camera.
    float projection_[4][4]{}; // Use the unrotated projection for culling.
    Matrix view_{};            // World to view space.
    Matrix back_{};            // View to world space.
    Matrix half_{};            // Current view to interpolated view.
    bool moving_{};
    float vertexPart_{}; // Scale for vertex displacement.
    float window_[4]{};  // Left, top, width, height
    // The cell origin is relative to the bottom left. A negative x selects the screen.
    int cellX_{-1}, cellY_{};
    float pictureWindow_[4]{}; // Restore the screen viewport after a silhouette pass.
    ScissorEntry scissor_{}, pictureScissor_{};
    // Screen copies persist across frames. Rotation maps t to u and s to v.
    // uEnd and vEnd bound the valid texels.
    struct Cover {
        float u0, u1, v0, v1, uEnd, vEnd, width, height;
    };
    Cover covers_[device::kCopies + 1]{}; // The last slot holds kOwnPicture.
    u32* listStart_{};

    // Cache pose matrices for the active view.
    std::vector<Matrix> made_;
    std::vector<u8> state_; // 0 unavailable, 1 ready, 3 requires a normal transform.
    u32 stamp_{};           // A matching pose stamp identifies the current view.
    u32 used_{};

    // Cache surface state separately from per-mesh transforms.
    const Surface* last_{};
    float lastStep_[2]{};
    bool plain_{};   // Select hand.v.pica.
    u32 switches_{}; // Vertex shader flags.
    struct Unit {
        u8 rows;
        bool normal;
        const Cover* cover;
        float size[3];
    };
    Unit measured_[3]{}; // A zero row count disables the per-mesh transform.
    bool measures_{};

    // Only restricted register fields can use a sentinel. RGBA values use all 32 bits.
    static constexpr u32 kUnknown = 0xDEADBEEF;
    u32 uniformMask_{};
    float uniforms_[28][4]{}; // Projection through movement, after the palette.
    u32 stage_[6][5]{};
    u32 unit_[3][6]{};
    u32 units_{}, bools_{}, buffer_{}, bufferColor_{}, format_{}, entry_{};
    u32 blendColor_{};
    u32 alphaTest_{}, operation_{}, blend_{}, logic_{}, depth_{}, cull_{}, marks_{}, markOperation_{};
    u32 access_{};
    float motion_{};
};

} // namespace citrogx

#endif // CITROGX_PAINTER_HPP
