# Keep directional shadows stable

Include `<citrogx/shadow_cascade.hpp>` for CPU coverage and material helpers. The application supplies the light direction, shadow images, sampling materials and draw order. The helpers allocate no targets.

## Keep the sun independent of the eye

Use a normalized, downward ray with Y bounded away from zero. Call `shadow::stationaryGrid(ray, right, up)` for the same orientation on both maps. Scale the two axes by the inverse map width in world units. Set them as rows zero and one of the light matrix. Snap the centre of each cached projection to its own texel grid. Keep the sampling matrix paired with the image that produced it.

Draw all casters whose light-space bounds touch the receiver window. A palm outside the camera can still shade a visible path. Pass the box centre and half-extents in model space, a model-to-light matrix and two ordered axis intervals to `shadow::overlaps`. Use the same test when reusing and rebuilding a cached layer. If bounds are unavailable, keep the caster.

Include rooted vegetation in both maps. In the distant map, cache one pose per instance. Include every root regardless of which mesh file it uses. Rebuild the distant map when the set of roots changes, the light turns, the subject leaves the tracking margin or the room changes. Keep animated leaves in the detailed pass. A partial or interrupted bake must be retried.

## Fade between maps

The split uses fractions of the full near map width. Reserve the maximum tracking drift, a clear border and space for the normal offset and filter. A 512-wide map with 10% drift and six reserved texels can use these limits.

```cpp
constexpr citrogx::shadow::Cascade split{.25f, .38f};
static_assert(split.fits(.10f, 6.f / 512));
auto grid = citrogx::shadow::receiver(light, model, shapeOrigin, subject);
float weight = split.triangle(grid, localTriangle);
```

Here `subject` is the tracking point in world space. Triangle positions are local to `shapeOrigin`. A snapped change in the map translation does not move the split. The farthest projected vertex controls the weight. Long triangles that exceed the safe region stay on the far map. Split large receivers during conversion for finer control. A small group of triangles can share a quantized weight to limit state changes.

For weight zero draw the distant material only. For one draw the detailed material only. In the overlap, copy the detailed surface into step memory and call `shadow::overlay(detail, weight)` before submission. On success draw the distant material first, then the modified copy with identical geometry, pose, cull state and alpha cutout. Use only opaque, depth-writing materials with the same projection, without stencil effects. On rejection draw the distant material alone. Avoid overlapping coplanar surfaces.

PICA compares depth on texture unit zero. Two passes allow one lookup per draw. The overlay tests equal depth, leaves depth untouched and mixes colour with a constant alpha. It preserves the cutout test. The library programs the blend constant per surface. Recompile consumers because the in-memory Surface layout changed. Native asset format 3 is unchanged.

Hold B in the cube example to inspect the transition between an averaged texture and the checker. Pause with A to compare the same pose.

### Add a middle map

Use `shadow::select(split, grid, localTriangle, 2.5f)` with a middle map 2.5 times the near width. The selection holds the base map, the detail map and the detail weight. Omit the scale for a two-map fallback. Keep the two overlap intervals disjoint. For a 1,280-unit near map and a 3,200-unit middle map, the outer blend covers 800 to 1,216 units. When clipping a copied layer, expand its window with `includeSubject` before rejecting casters.

For a single opaque material, assign one byte per triangle to encode the map pair and rounded weight. Pass the indices, keys, a separate output span and a callback to `shadow::group<34>`. It skips key 255, preserves winding and order within each bucket, and calls the callback once per nonempty bucket. Keys must be below the bucket count or 255. If space runs out or a key is invalid it returns false before emitting any draws. Do not reorder translucent, stencil or order-dependent surfaces.

## Avoid a dark strip on repeated boards

On New 3DS a tall ETC1 image can sample unrelated texels at oblique angles when its last mip is eight pixels wide. Set `image.flags |= citrogx::native::ImageGuardMip` before submitting affected images. The 128 × 512 test chain then ends at 16 × 64. The original texels, UVs, level bias and filter remain intact. The guard is opt-in. Use `citrogx::lastMip(image, true)` from `<citrogx/mip_range.hpp>` to check the limit.
