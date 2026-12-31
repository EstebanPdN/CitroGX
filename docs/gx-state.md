# GX material and raster states

Use these headers when a port already knows its vertex streams, texture units and render targets. They select PICA200 register values for a fixed subset of GX state. The port owns the draw order, command list, shader and GPU queue.

- [Material identifiers and register bank](../include/citrogx/gx/material.hpp) provides a C++17 producer interface using only `stdint.h`. C++20 adds the bank of combiner stages.
- [Raster settings](../include/citrogx/gx/raster.hpp) provides the C++20 mapping to `citrogx::native::PixelState`.

Neither header needs libctru. Both work with an ordinary host compiler.

## Choose a material

Each input tuple holds four GX selector bytes in A, B, C, D order. The low nibble of the identifier selects the RGB expression. The upper nibble selects opacity. The producer can store the identifier with a batch even when another thread submits it.

```cpp
#include <citrogx/gx/material.hpp>

namespace state = citrogx::gx;
constexpr auto rgb = state::color(state::tuple(15, 8, 10, 15));
constexpr auto opacity = state::alpha(state::tuple(7, 4, 5, 7));
constexpr auto id = state::materialId(rgb, opacity);
static_assert(state::knownMaterial(id));
```

A C++20 consumer can then bind that identifier to a texture unit. This example multiplies the first texture by the vertex color in both channels.

```cpp
constexpr bool checkStage() {
    state::MaterialStage stage{};
    return state::materialStage(stage, id, 0, true) && stage.combiner == 0x10001;
}
static_assert(checkStage());
```

The five output words are source, operand, combiner, color and scale in TEXENV register order. A failed lookup leaves the output unchanged. Units 0, 1 and 2 select images. Unit 3 (`fixedUnit`) reads the stage constant. Passing `false` for the raster argument means that the stage has no vertex color. GX then reads zero, and `RasterToWhite` selects the texture alone.

The bank combines 14 color expressions, 10 opacity expressions, four texture choices and two raster choices at compile time. It includes modulation, decals, interpolation, direct inputs, addition and fixed-factor multiply-add. For an explicit constant, pass the fifth argument in `0xAABBGGRR` order. Only the channels selected by `usesColorConstant` and `usesAlphaConstant` use this argument. The white interpolation presets and the additive RGB preset set RGB to white independently.

The identifier describes inputs only. Validate bias, scale, output register, channel swaps and indirect operations in the producer before selecting a preset. `TextureScaleBias` uses the same constant for the factor and the addend. `DoubleTextureScaleAdd` doubles the sum of a scaled texture and the previous color. These presets cannot reproduce independent constants in a single stage. `Initial` marks a stage without inputs.

`Context::stage` makes these checks for you. It takes the scale of the stage, so the sum of a scaled texture and the previous color works with a scale of 1 or 2. It returns false if register 0 and the constant differ for `TextureScaleBias`, for the bump channels, and for a stage whose four inputs are the previous value. `GX_COLOR_ZERO` and `GX_COLOR_NULL` read zero.

 Check the hardware's read limits when combining several stages and ensure that a previous value exists wherever a preset uses one.

## Bind the raster state

Initialize the destination once and preserve it across changes. A logic operation keeps the previous blend function in its inactive register.

```cpp
#include <citrogx/gx/raster.hpp>

constexpr bool checkDepth() {
    citrogx::native::PixelState pixel{};
    citrogx::gx::RasterState state{};
    state.depthEnabled = 1;
    state.depthTest = 1;
    state.writeDepth = 1;
    const auto route = citrogx::gx::bindRaster(pixel, state);
    return route == citrogx::gx::AlphaRoute::Single && pixel.depth == 0x1f61;
}
static_assert(checkDepth());
```

| Field | Convention |
| --- | --- |
| `cull` | 0 disables culling, 1 culls front faces and 2 culls back faces under the clockwise-front convention. Skip a draw with both faces culled before binding. |
| `depthTest`, `test0`, `test1` | GX order is never, less, equal, less or equal, greater, unequal, greater or equal, always. Depth uses near 1 and far 0. Alpha uses the ordinary comparison direction. |
| `writeColor`, `writeAlpha` | Color writes include alpha. Alpha alone can be enabled with color writes off. Depth writes require the depth test to be enabled. |
| `blendMode` | 0 copies, 1 blends with the two factors, 2 uses one of 16 logic operations and 3 subtracts the source from the destination. |
| `sourceFactor`, `destinationFactor` | 0 and 1 are zero and one. 2 and 3 select the other color and its inverse. 4 through 7 select source alpha, inverse source alpha, destination alpha and inverse destination alpha. |
| `pixelFormat` | 1 supplies destination alpha. Other values use one for destination alpha and zero for its inverse. |
| `combine` | 0 means AND, 1 OR, 2 XOR, 3 XNOR. Each comparison uses the corresponding eight-bit reference. |

PICA200 exposes one alpha test. `bindRaster` always writes a complete selection and returns an `AlphaRoute`. `Single` means the two comparisons reduce to one test or an unconditional pass. `FirstOnly` keeps the first test when a second test would be needed. `Compatibility` retains the historical single-comparison choice for the remaining lossy cases, such as OR with an unconditional pass and a nontrivial comparison. Applications requiring an exact result should use a temporary state and accept only `Single`.

## Select an exact alpha comparison

[exactAlpha](../include/citrogx/gx/alpha.hpp) resolves pairs of comparisons using two constexpr tables. The first table combines the results on five regions around the ordered reference values. The second selects a native PICA200 comparison after removing empty regions. When the references differ by two, the middle region contains just one alpha value, which can also be tested for equality or inequality. The selection uses integer lookups and has no per-pixel CPU loop.

```cpp
#include <citrogx/gx/alpha.hpp>

constexpr bool selectTest() {
    std::uint32_t word{};
    // alpha > 10 AND alpha < 12 is equivalent to alpha == 11.
    return citrogx::gx::exactAlpha(word, 4, 10, 0, 1, 12) &&
           word == citrogx::native::alphaWord(citrogx::native::Compare::Equal, 11);
}
static_assert(selectTest());
```

The function returns false and preserves the destination for an invalid input or an expression requiring more than one PICA200 test. For example, the interval strictly between 10 and 13 contains two values. No single test can select that interval. A renderer must choose another path or report the unsupported draw.

[Context::raster](../include/citrogx/gx/context.hpp) applies this exact selection to the remaining cases after `bindRaster`. The context also honors independent RGB and alpha masks. The lower-level `bindRaster` retains the color-write convention in the table above for existing ports. With either interface, check the returned route before submitting.

## Contract coverage

The [alpha contract](../tests/gx_alpha_contract.hpp) checks all 256 input values for each of 25,600 combinations of ordered reference pairs, comparisons and joins. It checks both acceptance and rejection against the truth table. The ten reference values include endpoints, adjacent values, one-value gaps and wider gaps.

The [GX state contract](../tests/gx_state_contract.hpp) compares all 1,120 material selections with independently encoded register words. It also checks invalid identifiers, invalid units, write masks, reversed depth, face culling, the four alpha operations, destination alpha, reverse subtraction and all 16 logic operations. The same function is checked with `static_assert` and is available to the contract runner.
