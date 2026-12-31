# Compile a flow for a port

Use `tools/gba_aot.py` at build time and `<citrogx/gba/flow.h>` in C11 or C++20.
The port reads its own format and supplies the callback functions. The toolkit
generates a map from byte positions to native functions. It has no dependency
on graphics initialization, a file system or Python on the console.

## Describe the positions

Use local offsets starting at zero. Give `compile_flow` the byte count, all
possible entry points and a decoder that returns a `Block`. For example, these
two records describe a choice to repeat or finish a task.

```python
from gba_aot import Block, compile_flow

records = {
    0: Block(2, "choose", (0, 2)),
    2: Block(1, "finish"),
}
header = compile_flow("task", 3, [0], records.__getitem__)
```

Write the result to a private build header. Include it once after declaring
the callbacks. Each callback has the signature `unsigned choose(void* user,
uint32_t position)`. Return the zero-based index of the next position in
`targets`. Return zero for a block with one destination or none. An empty
target list ends the task at `CGX_GBA_FLOW_END`.

The compiler follows both arms, loops and resume sites. It rejects overlapping
blocks and out-of-range destinations. Add roots for sites that a callback or
saved state can enter from outside the graph. Use `relative(size, end, -3, 4)`
to rewind three four-byte frames or rail records from `end`.

## Keep each caller's state

Initialize a `CgxGbaCursor` with the entry position, a caller-owned array of
return positions, zero depth and the array capacity in elements. Pass the
cursor, the flow and your application state to `cgxGbaFlowStep`. Each call
runs one block. Limit the number of blocks per tick when a flow can loop.

Use `resume=position` for a call and `returning=True` for a return. For an
audio scheduler, give each track its own cursor and stack. Save both with
the track so that a suspended block can resume across ticks. A failed
transition leaves the cursor in place. The callback may already have changed
the application state. Treat failure as an error before retrying.

## Store sparse controls

For a text bank, pass `sparse(name, size, entries)` pairs of byte offsets and
`CgxGbaFunction` names for the controls. A page holds a mask and the first
function index for 32 bytes. Use `cgxGbaFlowSpan` to check a range before
reading it. A lookup with `cgxGbaFlowFind` returns null at unmarked positions.
Only a port that verified its literal runs at build time can treat those
positions as glyphs. A sparse callback advances its own cursor.

Use trusted generated tables. Check that the data loaded at runtime matches
the input to the compiler before using these positions. Keep source data and
generated game headers out of the library.

See [the synthetic generator](../tests/generate_gba_flow.py) and
[the C and C++ checks](../tests/gba_flow.h) for complete examples.
