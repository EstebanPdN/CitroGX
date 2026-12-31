# Generate normals for painted meshes

Include `<citrogx/normals.hpp>` in a C++20 translation unit. Both helpers run on the CPU. The caller provides all storage.

## Prepare one draw group

Reserve slot 1 in each vertex before conversion. Store three position floats at offset 0 and four signed shorts at offset 12. Keep texture coordinates and colors after byte 19. Set the fourth short to zero for a rigid mesh. For skinning, store three times the matrix slot within the group. A movement stream already owns this slot and requires a separate layout.

Pass the exact bytes for one group, its stride in bytes, triangle indices and one `Scratch` per vertex. For a skinned group, supply its bind matrices in slot order. The palette maps vertices into a common space. Split groups where the same slot refers to different matrices. Split vertices along hard edges. Share vertices where the normal should be smooth.

```cpp
#include <citrogx/normals.hpp>

struct Vertex {
    float position[3];
    std::int16_t normalAndRow[4];
    std::uint8_t color[4];
};

bool prepare(std::span<Vertex> vertices, std::span<const std::uint16_t> indices,
             std::span<citrogx::normals::Scratch> scratch,
             std::span<const citrogx::Matrix> palette = {}) {
    return citrogx::normals::generate(std::as_writable_bytes(vertices), sizeof(Vertex),
                                      indices, scratch, palette);
}
```

Use a stride of 20 to 252 bytes in multiples of four. Supply at most 65,536 vertices, up to 20 matrices and separate spans. The default winding is clockwise. Pass `Winding::Counterclockwise` as the last argument to reverse it. Each face contributes its area to the average. The helper transforms the result back into joint space and writes three signed shorts per vertex at scale 16,384. Matrix rows, UVs and color bytes stay intact.

A false result leaves the vertices unchanged. Check ranges, winding, matrix rows and finite coordinates. Every vertex needs a nonzero accumulated normal. Unused vertices, cancelling faces, singular matrices and arithmetic overflow can fail the operation. Scratch data can change on failure.

After success, set `native::ShapeNormal` on the shape and retain `native::ShapeSkin` for skinning. Use `Pose::even` to request a scale check for nonuniform transforms. Generate normals once before submitting the mesh. When reusing registered memory, wait for its last use with `waitDrawn` and stop on failure. Call `memoryTaken` before writing. Flush the CPU cache before registering the range again with `fileLoaded`.

## Light the painted color

`directionalLight` approximates parallel rays using a distant point light with zero falloff. Supply a nonzero direction from the sun toward the scene, an origin near the subject, nonnegative RGB intensities and a positive distance up to 2³⁰. The helper normalizes the direction. Invalid or unrepresentable input leaves the light unchanged. Choose a distance much larger than the radius of the lit scene.

```cpp
bool lightPaint(citrogx::Surface& surface, citrogx::Light& sun, citrogx::normals::Vector center) {
    using namespace citrogx;
    if (surface.light[0]) return false;
    if (!normals::directionalLight(sun, {0, -4, 3}, center, {.6f, .6f, .6f}, 1000000.f))
        return false;
    surface.light[0] = &sun;
    surface.channel[0] = native::ChannelVertexMaterial | native::ChannelLit | native::ChannelLight0;
    for (int i = 0; i < 3; ++i) surface.colors.ambient[i] = 140;
    return true;
}
```

Use a surface whose look reads vertex RGB. Keep the light and surface alive and unchanged until the draw completes. The example leaves the alpha channel configuration alone. Directional lighting gives a surface a darker side. Occlusion between objects requires a separate shadow pass.
