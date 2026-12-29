// Draw native models of Nintendo 64 games. See n64.h for the data and tools/n64 for the converter.
#ifndef CITROGX_N64_HPP
#define CITROGX_N64_HPP

#include "citrogx/n64.h"
#include "citrogx/render.hpp"

namespace citrogx::n64 {

// Start the engine with the vertex programs for N64 models. mesh() and copies() are not available.
// batch() and quads() draw surfaces without light.
bool start(void (*report)(const char* line) = nullptr);

// Select the pack and its tables. Flush the pack from the CPU cache first. Return false if the key,
// the version or a range is incorrect. Keep the pack until stop().
bool use(const N64Pack* pack, const N64Tables& tables);
// Return the image, or null if the number is incorrect.
const native::Image* image(std::uint32_t number);
inline const native::Image* image(const N64Texture& texture) {
    return image(texture.image);
}

// Return the indices of a list with N64_LOOSE. The program makes the vertices for them.
const std::uint16_t* indices(const N64List& list);

// Record one list. The renderer copies the state and borrows the list and the pose.
void draw(const N64List& list, const Pose* pose, const N64State& state);
// Record vertices that the game made in this step. Use vertices<N64Vertex>() for them.
void draw(const N64Material& material, const Pose* pose, const N64State& state,
          const N64Vertex* vertices, const std::uint16_t* indices, unsigned count);

} // namespace citrogx::n64

#endif // CITROGX_N64_HPP
