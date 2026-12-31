// Turns what the game drew in a step into the PICA's commands for one picture. There are two painters from one source
// (painter_class.inc, painter.cpp): `Painter` of the New 3DS, which can draw the HD mode, and `OldPainter` of the Old 3DS,
// for which everything of that mode is a constant that says no. The compiler leaves all of it out: with it one mesh took
// more instructions than the 16 KB that the Old's processor keeps at hand.
#ifndef WW_RENDER_PAINTER_HPP
#define WW_RENDER_PAINTER_HPP

#include "device.hpp"
#include "frustum.hpp"
#include "record.hpp"
#include "shadow_indices.hpp"
#include "face_visibility.hpp"
#include "shadow_history.hpp"
#include "sun_map.hpp"
#include "shadow_soften.hpp"
#include "sun_pieces.hpp"
#include "lamp_window.hpp"
#include "lamp_mask.hpp"
#include "skin_bounds.hpp"
#include "video.hpp"
#include "veil.hpp"

#include <vector>

namespace render {
extern unsigned gLoudTriangles, gLoudDraws; // What the scenery hides would have cost, with gHdTry 253
extern unsigned gNoteDepths[18];
extern unsigned gNoteTriangles[2048]; // For costs(): what each drawing sends

// What every picture needs and no step brings.
struct Fixed {
    std::vector<u32> program, hdProgram[2]; // hdProgram: without lamps, with them
    u32 entry[2]{};                  // Where each starts: scene.v.pica, hand.v.pica
    const native::Image* copies[device::kCopies]{}; // Of the picture itself (render::Copy)
    const native::Image* silhouettes{};
    const native::Image* mist{};
    const native::Image* picture[device::kCopies]{}; // The buffers drawn into, each as the copy of that kind reads it
    const native::Image *wide{}, *glow[device::kGlows]{}; // For the HD mode; null on an Old 3DS
    const native::Image* sun{};      // Null: no shadows of the sun
    const Vertex* screenQuad{};
    const native::Image* fogRamp{};  // Alpha rises evenly from 0 to 1 along s
    const native::Image* slowRamp{}; // The HD mode's (fog_mix.hpp), along t by how bright the fog is
    const native::Image* lamp{};     // Alpha falls from the middle to all sides
    const native::Image* rim{};      // Red: the game's ramp from shade to light along s. Green: the light of an outline along t. Null on an Old 3DS
    const native::Image* hue[9]{};   // The fog ramp, that of the HD mode for each brightness, and along t half of a colour whose blue goes from 0 to 4 times its red
    const native::Image* white{};
    const native::Image* black{};     // No direct sunlight reaches this face
    const u16* quads{};              // Corners 0 1 2 0 2 3, 4 5 6 4 6 7, ... for kQuads quads
};
constexpr unsigned kQuads = 4096;
constexpr std::size_t kSurfaceRoom = 352, kGroupRoom = 4 * 3 * native::kGroupMatrices + 64; // Words, more than any needs
// One piece of a sun's map, and what the picture itself needs after it
constexpr std::size_t kPieceRoom = 100 * 1024;
bool shows(const CopyEntry& c);      // Whether something that is drawn after a copy shows it

unsigned crookedImages();            // How often an image was left out because of its address

// A place that is no number, or one beyond the PICA's, stops the real GPU for good; the emulator only draws nothing. Hits,
// gusts and smoke can bring one: a direction made of a zero length is enough. Such a thing is left out and noted here.
struct Unsound { unsigned batches, matrices; unsigned short width, height; unsigned flags, vertex; float place[3]; };
Unsound unsoundThings();

struct Count {
    unsigned draws{}, triangles{}, culled{}, words{};
    bool overflow{};
    unsigned parts{};                // The picture's lists
    device::Part part[device::kMostParts]{};
};

// In the place of something that only the HD mode has: always its first value, whatever is written.
template <class T> struct Never {
    constexpr Never() = default;
    constexpr Never(const T&) {}
    constexpr operator T() const { return T{}; }
    constexpr T operator->() const { return T{}; }
    constexpr Never& operator=(const T&) { return *this; }
    constexpr Never& operator|=(const T&) { return *this; }
};
struct NoHd {
    static constexpr float gain{}, sky{}, edge{}, rim{}, under{}, round[3]{}, way[3]{}, center[3]{}, reach{}, toward[3]{}, shade[3]{}, corners{}, person[3]{}, close{}, lava[3]{}, water[3]{}, cover{};
    static constexpr std::uint8_t glow{};
    static constexpr float molten{};
    static constexpr bool slowFog{}, walled{};
    static constexpr unsigned scenery{}, lamps{};
    static constexpr Hd::Lamp lamp[Hd::kLamps]{};
    constexpr NoHd& operator=(const Hd&) { return *this; }
};
// Counts eyes in all sessions: a pose that outlives a painter must not take its number for one of the next painter's.
inline std::uint32_t gPoseStamp{};
struct PainterTrace { unsigned cached, nearMap, closeMap, clear; };

#define WW_PAINTER Painter
#define WW_PAINTER_HD 1
#define WW_HD_ONLY(...) __VA_ARGS__
#include "painter_class.inc"
#undef WW_PAINTER
#undef WW_PAINTER_HD
#undef WW_HD_ONLY
#define WW_PAINTER OldPainter
#define WW_PAINTER_HD 0
#define WW_HD_ONLY(...) Never<__VA_ARGS__>
#include "painter_class.inc"
#undef WW_PAINTER
#undef WW_PAINTER_HD
#undef WW_HD_ONLY

} // namespace render

#endif // WW_RENDER_PAINTER_HPP
