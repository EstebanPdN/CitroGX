# Ordered quads on PICA200

Some games already provide the draw order. A background can be a set of tile strips,
the world can be a list of spans, and a status panel can be one image. In this
case the game can call [QuadList](../../include/citrogx/quads.hpp) directly.
The [postcard example](../../examples/quads/main.cpp) uses a libctru queue and
reads back both images. It needs no game files. This API requires the 3DS build.

## Keep the order

Use one list for a picture. Call `open` with exclusive access to GPUCMD. It
captures the vertex program and builds an immutable table of 16-bit indices.
The maximum is 16,384 quads, or 65,536 vertices. Each quad costs 128 bytes of
vertices and 12 bytes of indices. The CPU writes and cleans the index table once.

1. Fence the preceding picture. Call `begin` with a 16-byte aligned command buffer
   in linear memory and its size in 32-bit words.
2. Save `used()` as the first quad. Call `reserve(n)` and check the pointer.
   Write the four corners in top-left, top-right, bottom-left, bottom-right order.
   Set all fields, including the second UV pair on untextured vertices.
3. Pass the saved offset and count to `draw`. Combine adjacent quads that share a
   view and textures. Preserve order across changes of material.
4. Call `split` after the last draw and before an external transfer. A nonempty
   segment ends on a 16-byte boundary. Submit the segments in order on one queue.
   Later segments rely on the earlier register state.
5. Before running the queue, clean all modified textures, the used vertex range and
   each command segment. Keep every allocation unchanged until the queue finishes.
   Call `close` only after the final fence. On a GPU timeout retain the allocations.

Check each return value. Discard an incomplete picture before submission.
Do not interleave this list with the scene worker or another PICA command stream.
Use disjoint allocations for the active target, texture inputs and scratch surface.

## Select the source of each pixel

The target is tiled RGBA8 in VRAM. Its physical dimensions must be multiples of
eight, at most 1024. Set `rotated` for the LCD, with physical dimensions of
240 by 400 or 240 by 320. The scissor is half-open in physical coordinates.
Textures use power-of-two dimensions from 8 to 1024, nearest sampling, and
RGBA8, RGB8, RGBA5551, RGB565 or RGBA4.

| Inputs | Combiner stage 0 |
| --- | --- |
| Vertex color | Replace with primary RGBA |
| Image | Replace with texture 0 |
| Image and mask | Interpolate texture 0 and primary color with texture 1 |

For a dithered span, put the first color in each vertex. Point all four first
UVs at the center of the second color in a palette. Let the second UVs vary
across a repeating black and white mask. The shader exports both coordinate
pairs. A zero mask selects the vertex color. An all-one mask selects the palette
entry. The other five stages pass the result through.

Use `replace` to write transparent pixels over previous geometry on an
intermediate target. Source-over blending would preserve the earlier color at
zero alpha. Switch to source-over when drawing this target over the background.
The target change flushes the previous color buffer and the texture bind
invalidates cached texels. Depth reads and writes stay disabled.

## Join adjacent strips

Use pixel **boundaries** for the outside edges of a strip. Test coverage at
the **centers** of its rows. Suppose one strip ends with row 19 and the next
starts with row 20. Both strips meet at y = 20. Ending one strip at 19 + 9/16
and starting the other at 20 + 7/16 leaves a 7/8 pixel gap. A readback at
native pixel centers can miss that gap. At increased internal resolution the
background shows through as a thin horizontal line.

For a sloping side, evaluate x at both boundaries, half a row beyond the first
and last centers. Round the vertices to the 1/16 grid. Compare the resulting
coverage at each row center with the source span. If it differs, shorten the
strip and repeat. A single row can always use a rectangle with integer edges.
Keep the mask coordinates continuous across the shared boundary.

## Replay a view

Set the third position component to disparity in pixels. Set `eye` to -1 and
then +1 on separate targets and issue the same range twice. The vertex program
applies the horizontal offset before scale and rotation. A zero disparity anchors
the interface. The second draw uses the same vertices and indices.

## Scale an intermediate target

At a fractional scale, a sloping edge in a rendered texture can differ from the
same edge in the native raster. This matters when an emulator increases the
internal resolution. For a destination coordinate i, choose source texel
`floor((2*i + 1) * sourceSize / (2*destinationSize))` relative to the crop.
Sample its center.

`nearest` draws vertical strips into a separate RGBA8 scratch texture. It then
draws horizontal strips from that texture into the destination. The first pass
replaces RGBA. The second uses the destination blend mode and scissor. A
256 by 224 crop scaled to 320 by 240 uses 560 quads in two draws. A 512 by
256 scratch texture is sufficient. Use an identity view transform. Supply
the destination and source rectangles in logical pixels and keep the scratch
texture alive through the fence.
