#pragma once
#include <cstddef>

namespace render {
// The game thread may borrow this span between steps for a synchronous
// memory capture. Worker writes must be joined before the next beginStep.
// Never includes the previous frame's vertices or the game's arena.
void* idleCommands(std::size_t& bytes);
}
