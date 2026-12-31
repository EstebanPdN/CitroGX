# Compile Lua 5.0 control flow to C++

`tools/lua50_aot.py` generates C++ functions from Lua 5.0 prototype data.
Use it at build time. The compiler for the target turns the generated functions
into native code. The generator needs Python 3.9 or later and the standard library.

A port supplies a trusted parser, its constant pools and its runtime operations.
CitroGX supplies the code generator. No Lua library, game data or console SDK is
required to generate the example.

See the [operation reference](#operation-reference) for all 35 instruction IDs.
For native events, the [host adapter guide](lua50-host.md) maps common C API
calls to bounded helpers or application responsibilities. A port that requires
native execution only must reject unbound chunks before entering a VM.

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
| 0 | nups | Captured upvalue count from 0 to 32. Use zero for a root |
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
- `lower(index, shape, child_upvalues)` emits a single definition. Pass each direct
  child's upvalue count in slot order. The default assumes zero for every child.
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

### Portable frame utilities

The optional C++20 header [lua50.hpp](../include/citrogx/lua50.hpp) supplies
`citrogx::lua50::Entry<AoFrame>` for `AoEntry`. Call `find<AoFrame>` with
the generated `aoEntries`, `aoPattern` and a `Shape` built from the six
metadata fields and a span of words. It checks the table bounds and matches
the full record. A null pointer indicates a miss. Use `index(source)` to
decode a signed operand after selecting its register or constant pool.

Use one `Cell<T>` per shared local variable. Call `bind(slot)` when capturing
a register and again after relocating its stack. Give each closure that
captures the same variable a reference to the same cell. `close()` saves the
value and releases the stack reference. The application owns the cells and
must keep them alive until the last closure releases them.

### Closure layout

Pass one or more complete trees in preorder to `compile_shapes`. Each parent
precedes all its children in slot order. The compiler resolves direct children
before it merges duplicate bodies. If two identical parent shapes have different
child capture counts, put those trees in separate banks. The generator rejects
such a conflict because the two shapes have the same lookup key and words.

A `CLOSURE` with N captures consumes the next N words. These words describe
bindings. The compiler keeps their positions for debugging and rejects branches
into them. A `MOVE` descriptor captures local register B by reference, encoded
as B. A `GETUPVAL` descriptor reuses parent upvalue B, encoded as `-1-B`.
The capture-aware overload of `aoCLOSURE` receives a pointer to that constant
array and its count. The zero-capture overload keeps its original signature.

### Operation reference

The generator lowers all 35 Lua 5.0 instructions. The adapter supplies the
semantics in the last column, including the application's numeric types and
metamethods. Prefix each operation with `ao` to get its helper name, except
for `JMP`, which uses `aoStep`. The first arguments are the frame and the
original PC plus one. R denotes a register, K a constant and U an upvalue.

| ID | Instruction | Remaining arguments | Adapter behavior and limits |
| --- | --- | --- | --- |
| 0 | MOVE | A, B | Copy R(B) to R(A) |
| 1 | LOADK | A, Bx | Copy K(Bx) to R(A) |
| 2 | LOADBOOL | A, B | Store boolean B. Generated code skips the next word when C is set |
| 3 | LOADNIL | A, B | Set R(A) through R(B) to nil, inclusive |
| 4 | GETUPVAL | A, B | Read shared U(B) into R(A) |
| 5 | GETGLOBAL | A, Bx | Read the environment entry named by K(Bx) |
| 6 | GETTABLE | A, B, RK C | Read R(B) at key RK(C) into R(A) |
| 7 | SETGLOBAL | A, Bx | Store R(A) under global name K(Bx) |
| 8 | SETUPVAL | A, B | Write R(A) to the shared U(B) |
| 9 | SETTABLE | A, RK B, RK C | Store RK(C) under key RK(B) in R(A) |
| 10 | NEWTABLE | A, B, C | Allocate a table with Lua 5.0 encoded allocation hints B and C |
| 11 | SELF | A, B, RK C | Save receiver R(B) in R(A+1) and read method RK(C) into R(A) |
| 12 | ADD | A, RK B, RK C | Add operands |
| 13 | SUB | A, RK B, RK C | Subtract C from B |
| 14 | MUL | A, RK B, RK C | Multiply operands |
| 15 | DIV | A, RK B, RK C | Divide B by C using the port's number format |
| 16 | POW | A, RK B, RK C | Raise B to C using the configured power function or metamethod |
| 17 | UNM | A, B | Negate R(B) |
| 18 | NOT | A, B | Return true only for nil or false. Zero is true in Lua |
| 19 | CONCAT | A, B, C | Concatenate R(B) through R(C) inclusive. At least two registers |
| 20 | JMP | none | Record the step. Generated code branches by signed sBx |
| 21 | EQ | A, RK B, RK C | Take the following jump if equality matches boolean A |
| 22 | LT | A, RK B, RK C | Take the following jump if B less than C matches A |
| 23 | LE | A, RK B, RK C | Take the following jump if B less than or equal to C matches A |
| 24 | TEST | A, B, C | If the truth value of R(B) equals C, copy R(B) to R(A) and return true |
| 25 | CALL | A, B, C−1 | Call R(A) with B−1 arguments, return C−1 results |
| 26 | TAILCALL | A, B, C−1 | Reuse the current activation when entering the callee. Close its captured locals first |
| 27 | RETURN | A, B | Return B−1 values from R(A), or all through top for B zero. Close captured locals |
| 28 | FORLOOP | A | Test R(A) plus step R(A+2) against limit R(A+1). Store the new index and return true to repeat |
| 29 | TFORLOOP | A, C+1 | Call R(A) with state and index, place C+1 results at R(A+2), return true if the first result is non-nil |
| 30 | TFORPREP | A | For table iteration, move the table to R(A+1) and install the global next function at R(A). Generated code jumps to the loop check |
| 31 | SETLIST | A, offset, count | Store count values starting at R(A+1) in table R(A), starting at key offset+1 |
| 32 | SETLISTO | A, offset | Store the open call results through top in R(A), then restore the frame top |
| 33 | CLOSE | A | Close all open upvalues from register A upwards |
| 34 | CLOSURE | A, Bx, optional bindings and count | Instantiate direct child Bx and bind its shared cells before publishing the closure in R(A) |

For comparisons, TEST and TFORLOOP, return true to take the paired jump.
A false result skips the jump. TFORLOOP needs temporary space through R(A+C+5).
Its iterator must complete synchronously. Both list instructions use offset
`Bx & ~31`. SETLIST receives count `(Bx & 31) + 1`.

CALL and TAILCALL with B zero use the current stack top. A result count of
minus one requests all results. Return false to continue directly, or true
to return `frame.action`. Restore the caller's registers before resuming at the
saved next index. Entry zero starts a function. Only call continuations can
resume. Other indices return `AO_BAD_PC`.

## Exercise the additional operations

The [flow fixture](../tests/lua50_flow.lua) uses three levels of closures, a
generic loop and a table constructor with open results. Generate its include
for the [C++ contract](../tests/lua50_flow.hpp) from the checked-in export.

```sh
python3 -IB tools/lua50_aot.py tests/lua50_flow.json --out build/lua50_flow.inc
```

The fixture adapter implements a deliberately small value domain. It squares
small integers, concatenates two decimal digits and supplies a fixed iterator.
A full port supplies its own coercions, metamethod dispatch, error propagation,
garbage collection and value ownership.

## Check coverage

Compile every root and nested prototype, including each build-time variant.
Changing a literal can change operand indices even when the source text
keeps its length. Fail the build if a required script or child is absent.
The generator checks opcode numbers, operand ranges, direct child counts,
capture descriptors, open call consumers, branches and final returns. It
does not prove termination, types, stack initialization or resource limits.
Only generate code from trusted parser output.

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
