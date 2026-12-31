// Draw native models of Nintendo 64 games. See n64.h for the data and tools/n64 for the converter.
#ifndef CITROGX_N64_HPP
#define CITROGX_N64_HPP

#include "citrogx/n64.h"
#include "citrogx/render.hpp"

namespace citrogx::n64 {

// Start the engine with the vertex programs for N64 models. mesh(), copies(), silhouette() and
// copyPicture() with Copy::Sharp or Copy::Depth are not available. Their memory is free for images.
// batch() and quads() draw surfaces without light.
// The engine keeps three steps and four command lists. A small game can make them smaller. Compare
// Numbers::words, recordBytes and vertexBytes with these sizes, and examine Numbers::lost.
struct Room {
    std::size_t stepBytes = 1536 * 1024; // Records and vertices of one step.
    std::size_t listWords = 160 * 1024;  // Commands of one picture.
};
bool start(void (*report)(const char* line) = nullptr, const Room& room = {});

// For vertex-heavy scenes. Upload eight preselected paths in place of per-vertex IFU branches.
// The original start() keeps the smaller command list. Both take the same packs and materials.
bool startSpecialized(void (*report)(const char* line) = nullptr, const Room& room = {});

// A pack with its tables. A game can have one, or one for each level that it loads.
struct Bank {
    const N64Pack* pack{};
    const native::Image* images{};
    const N64Vertex* vertices{};
    const std::uint16_t* indices{};
    N64Tables tables{};
    // Only for a pack with its own tables.
    const N64Material* materials{};
    const N64List* lists{};
    std::uint32_t materialCount{}, listCount{};
    void* memory{};
};
// Open a pack. Flush it from the CPU cache first. Return false if the key, the version or a range is
// incorrect, or if there is no memory for the records. Keep the pack and the bank until close().
bool open(Bank& bank, const N64Pack* pack, const N64Tables& tables);
bool open(Bank& bank, const N64Pack* pack); // The tables are in the pack.
// Call finish() before you close a bank that a step used. The program releases the pack.
void close(Bank& bank);
// Return the image, or null if the number is incorrect.
const native::Image* image(const Bank& bank, std::uint32_t number);
inline const native::Image* image(const Bank& bank, const N64Texture& texture) {
    return image(bank, texture.image);
}
// Return the indices of a list with N64_LOOSE. The program makes the vertices for them.
const std::uint16_t* indices(const Bank& bank, const N64List& list);

// Record one list. The renderer copies the state and borrows the bank, the list and the pose.
// Between beginLayer() and picture(), it draws into the layer: without depth, and with the alpha of the draw.
void draw(const Bank& bank, const N64List& list, const Pose* pose, const N64State& state);
// Record vertices that the game made in this step. Use vertices<N64Vertex>() for them.
// Without indices, each four vertices are a quad and the count is six for each quad.
// With an image, the material uses it instead of its number.
constexpr unsigned kMostIndices = 4096 * 6; // Without indices.
void draw(const Bank& bank, const N64Material& material, const Pose* pose, const N64State& state,
          const N64Vertex* vertices, const std::uint16_t* indices, unsigned count,
          const native::Image* image = nullptr);

} // namespace citrogx::n64

#endif // CITROGX_N64_HPP
