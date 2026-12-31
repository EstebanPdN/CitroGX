#pragma once
// Between render.cpp and veil.cpp
#include "render/render.hpp"

#include <atomic>

namespace render {
class Veil;
extern std::atomic<unsigned> gVeiledTriangles; // Of the scenery and of things, that the painter left out
// Every mesh the scene draws: what is solid and never moves will hide what lies behind it.
void gatherScenery(const Surface& surface, const Pose& pose, const native::Model& model, unsigned shape);
// What hides things from an eye of this step, now and a step ago. False: nothing does.
bool veilsOf(const Matrix& view, const Veil* (&veil)[2]);
// Between two sessions: what the last one saw is no step of the next.
void forgetVeils();
} // namespace render
