// Compile this unit twice. The runner executes the same entry points on an ARM11 MPCore model.
#include <citrogx/commands.hpp>
#include <citrogx/gba/tiles.h>
#include <citrogx/parameters.hpp>
#include <citrogx/snes/tiles.hpp>
#include <render/parameters.hpp>

using Byte = std::uint8_t;
using Half = std::uint16_t;
using Word = std::uint32_t;
namespace core = citrogx::native;
static_assert(sizeof(core::Registers) == 52 && sizeof(native::Registers) == 52);
static_assert(offsetof(core::Look, derived) == 156 && offsetof(native::Look, derived) == 156);

extern "C" {
void material(const core::Look& look, const core::Registers& c, Byte (&out)[core::P_Count]) {
    core::parametersOf(look, c, out);
}
void enhanced(const native::Look& look, const native::Registers& c, Byte (&out)[native::P_Count]) {
    native::parametersOf(look, c, out);
}
void colors(const core::Look& look, const core::Registers* c, Byte (*out)[core::P_Count]) {
    for (unsigned i = 0; i < 256; ++i) {
        material(look, c[i], out[i]);
    }
}
bool gba(Half* out, const Half* in, unsigned count) {
    return cgxGbaPalette(out, in, count);
}
void snes(Word* out, const Half* in, unsigned level) {
    for (unsigned i = 0; i < 256; ++i) out[i] = citrogx::snes::bgr555(in[i], level);
}
bool uniforms(Word* out, const Byte* in, unsigned rows, unsigned capacity) {
    citrogx::Words list(out, out + capacity);
    return list.packedRows(0, rows, in);
}
}
