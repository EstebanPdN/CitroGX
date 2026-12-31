# Compile Lua 5.0 control flow to C++

`tools/lua50_aot.py` generates C++ functions from Lua 5.0 prototype data.
Use it at build time. The compiler for the target turns the generated functions
into native code. The generator needs Python 3.9 or later and the standard library.

A port supplies a trusted parser, its constant pools and its runtime operations.
CitroGX supplies the code generator. No Lua library, game data or console SDK is
required to generate the example.

## Generate the example

Run this command from the repository root.

```sh
python3 -IB tools/lua50_aot.py examples/lua50/demo.json --out build/lua50_generated.inc
```

Add the output directory to your compiler's include path. Compile
[`examples/lua50/main.cpp`](../examples/lua50/main.cpp) with C++20. The example
uses an integer frame and a callback defined in
[`frame.hpp`](../examples/lua50/frame.hpp). It links without a Lua runtime.

The example implements a small calculation. It returns zero for negative input.
For other inputs it adds the third constant and calls the doubling function.
With input 20 and a constant of 1 the result is 42.
The [C++ contract](../tests/lua50_contract.hpp) also changes the constant,
suspends the callback and resumes it at the return instruction. It rejects an
invalid callback and an invalid continuation.

## Use the generator from another port

CMake 3.21 or newer can attach generation to the target that compiles
the adapter. The target gets a private include directory and a dependency
on both the compiler script and the JSON input.

```cmake
include(path/to/CitroGX/cmake/CitroGXLua50.cmake)
citrogx_lua50(my_game scripts/exported.json)
```

The generator is optional. No generated code or Lua runtime is linked into
the renderer library itself. To exercise the adapter on 3DS, build with
`-DCITROGX_3DS_CONTRACTS=ON` and run `contracts.3dsx`.

## Export source at build time

The [optional exporter](../tools/lua50_export.c) parses a source file with
a matching local Lua 5.0 source tree. It never opens the standard script
libraries or calls the loaded chunk. Set `LUA50` to that tree and build
the exporter with the same number configuration as the port.

```sh
cc -std=gnu99 -DNDEBUG -I"$LUA50/include" -I"$LUA50/src" \
    tools/lua50_export.c "$LUA50"/src/*.c "$LUA50/src/lib/lauxlib.c" \
    -lm -o lua50_export
./lua50_export examples/lua50/score.lua > score.json
python3 -IB tools/lua50_aot.py score.json --out build/lua50_generated.inc
```

The shipped demo JSON was exported from [score.lua](../examples/lua50/score.lua).
It includes the root and its child, in preorder. The optional `constants` array
has one entry per original prototype, in the same order as `shapes`. A string
is exported as hex bytes, a number as a C hexadecimal float string, and
booleans and nil as JSON booleans and null. The C++ emitter handles only
the shapes. The port binds the remaining data to the right function.
The tiny example hard-codes the two body indices for this specific input.
For a changing bank always use the mapping below.

## Export a prototype

A *shape* is the ordered list of fields below. It describes one function.
Keep an association between each shape and its own constants, child prototypes
and source locations. Several functions can share one body and use different
constants.

| Index | Field | Meaning |
| --- | --- | --- |
| 0 | nups | Number of captured upvalues. Must be zero |
| 1 | params | Number of fixed parameters |
| 2 | vararg | 0 or 1 |
| 3 | stack | Register count, from 1 to 250 |
| 4 | constants | Constant pool size, up to 65,535 |
| 5 | children | Child prototype count, up to 65,535 |
| 6 | count | Number of instruction words |
| 7 onward | words | Unsigned 32-bit Lua 5.0 instructions, in program order |

For an exported file, use UTF-8 JSON. Set `format` to `lua50-shapes-v1` and
supply a `shapes` array. This one-function bank contains only a return.

```json
{
  "format": "lua50-shapes-v1",
  "shapes": [[0, 0, 0, 2, 0, 0, 1, 32795]]
}
```

Read the words as integers in the source format's byte order before exporting
them. The opcode occupies bits 0 through 5. C occupies bits 6 through 14,
B occupies bits 15 through 23, and A occupies bits 24 through 31. Bx combines
B and C. A signed jump uses Bx minus 131,071. Bytecode for other Lua versions
can have different fields and operation numbers.

## Use the Python API

With `tools` on the Python module path, pass lists or tuples directly.

```python
from lua50_aot import compile_shapes

shape = (0, 0, 0, 2, 0, 0, 1, 32795)
source, ordered = compile_shapes([shape, shape])
body_ids = {row: index for index, row in enumerate(ordered)}
assert len(ordered) == 1 and body_ids[shape] == 0
```

- `compile_shapes(shapes)` returns the C++ source string and ordered unique tuples.
- `emit(shapes)` returns just the C++ source string.
- `lower(index, shape)` emits a single function definition with a nonnegative index.
- `fingerprint(words)` gives a 32-bit lookup key. Always compare all seven fields
  and every word to distinguish shapes with the same key.

Generate your package and table in the same build. Body indices depend on the
whole bank and can change when a script changes. Bind both artifacts to the
same build identifier if you load indices from an external package.

## Supply the C++ adapter

Include the generated file once, inside your own namespace, after defining
`AoFrame`, `AoEntry`, `AO_BAD_PC` and the operations used by the input.
The [example adapter](../examples/lua50/frame.hpp) shows the required field
order for `AoEntry`. Each row of `aoEntries` has a key, an offset in words
into `aoPattern`, the seven fields above, and a function pointer.
The pattern array supports exact matching and diagnostics.

Start a function with `aoEntries[id].run(frame, 0)` after checking the ID.
Branches use direct C++ labels. The switch at function entry selects a saved
call continuation. It runs only when the caller resumes a body.
The adapter supplies register access, table operations, allocation and error
handling. The small example implements only the operations in its input.

Every helper takes `AoFrame&` and the next instruction index first. Preserve
that index if a helper needs source locations or can suspend. The remaining
arguments follow the table. An RK operand is a nonnegative register index
or a negative value `-(constant_index + 1)`.

| Operations | Remaining arguments and behavior |
| --- | --- |
| MOVE, LOADNIL, LOADBOOL | A, B. The generator emits the skip for LOADBOOL |
| LOADK, GETGLOBAL, SETGLOBAL, CLOSURE | A, Bx. Resolve Bx in the current constant or child pool |
| GETTABLE | A, register B, RK C |
| SETTABLE, ADD, SUB, MUL, DIV | A, RK B, RK C |
| NEWTABLE | A, B, C using the original allocation hints |
| SETLIST | A, starting offset, number of array values |
| EQ, LT, LE | A, RK B, RK C. Return true to take the following jump |
| TEST | A, register B, C. Copy B to A on the taken branch |
| FORLOOP | A. Update the loop index and return true to repeat |
| JMP | Call `aoStep` with the first two arguments only |
| CALL, TAILCALL | A, B, C minus one. Return false to continue, or true to return `frame.action` |
| RETURN | A, B. Return the application's completion status |

Use helper names such as `aoLOADK` and `aoCALL`. Preserve the Lua convention
for variable-length argument and result lists. A call with B equal to zero
uses the current top of the stack. A result count of minus one requests all
results. Restore the caller's registers before resuming at the saved index.
A jump into any other location returns `AO_BAD_PC`.

## Check coverage

Compile every root and nested prototype, including each build-time variant.
Changing a literal can change operand indices even when the source text
keeps its length. Fail the build if a required script or child is absent.
The generator rejects unsupported operations, captured upvalues, invalid
operand ranges, bad branch targets and missing returns. It checks structure.
Use a trusted parser to establish types, valid stack use and child ownership.

Run `python3 -IB tests/lua50_aot.py` to check input validation and reproducible
output. On the target, compare script events, results and callback order with
the original program. Track calls to any interpreter a port keeps for
compatibility separately from native calls.

## Measure a generated callback on 3DS

Building the 3DS contracts also produces `lua50_benchmark.3dsx`. It runs
the generated score callback and an equivalent handwritten C++ function
through the same function-pointer signature. Each path receives the same
65,536 inputs, alternating the order of the paths. The program warms both
paths, checks every round's total against 4,227,072 and prints the median
of seven rounds in system ticks. A failed total invalidates the comparison.

The measurements include input selection and accumulation. They exclude
the compiler, loading, dynamic Lua tables, memory allocation, rendering
and display waits. They apply to this small integer adapter only. Keep
the emulator settings fixed and measure the actual callback distribution
of a port before drawing conclusions about speed or memory.
