#ifndef WW_RENDER_CHECK_LISTS_HPP
#define WW_RENDER_CHECK_LISTS_HPP

#include "words.hpp"

namespace render {

struct ListsDiffer {
    unsigned drawings{}, different{};
    unsigned stretched{};            // Drawings of `one` alone that take the exact way for normals, which is no fault
};
// `line`: where the first difference lies. `sharedFog`: the HD mode estimates its fog once for both pictures, from the depth of
// the halfway one. The fog's row may then differ by one part in 50 and a stage's constant by two steps of a colour.
ListsDiffer compareLists(const u32* one, std::size_t oneCount, const u32* two, std::size_t twoCount, char* line, std::size_t size, bool sharedFog = false);
unsigned missingDrawings(const u32* some, std::size_t someCount, const u32* all, std::size_t allCount);
bool clearsScreen(const u32* words, std::size_t count, u32 colorAddress);

} // namespace render

#endif // WW_RENDER_CHECK_LISTS_HPP
