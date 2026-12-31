# Native callbacks for a Lua 5.0 port

Use [lua50_host.hpp](../include/citrogx/lua50_host.hpp) when an event already
has a native handler and the port owns the argument types. This optional
C++20 header supplies a fixed-capacity stack, named callbacks and a private
reference table. It allocates no heap storage of its own. It has no dependency
on Lua, the renderer or the [AOT generator](lua50-aot.md).

The [AOT generator](lua50-aot.md) translates the control flow of script
functions. A different problem arises at the application boundary. A caller
typically registers a closure, looks up an event by name, supplies arguments
and consumes the results. The header handles that narrower problem when a
static binding table is sufficient. Existing code that calls the Lua C API
continues to use its runtime until the port explicitly migrates each call.

## Standalone example

Save this as `event.cpp`. Compile it with a C++20 compiler and the CitroGX
`include` directory on the include path. It requires no generated files.

```cpp
#include <citrogx/lua50_host.hpp>

using Stack = citrogx::lua50::HostStack<int, 8>;

int advance(Stack& frame, void* context) {
    if (frame.top() != 1) return -1;
    const int next = *frame.at(1) + *static_cast<int*>(context);
    return frame.push(next) ? 1 : -1;
}

int main() {
    int increment = 3;
    const Stack::Binding events[] = {{"advance", advance, &increment}};
    Stack stack;
    const auto* event = Stack::find(events, "advance");
    if (!event || !stack.push(39) || !stack.call(*event, 1, 1)) return 1;
    return stack.top() == 1 && *stack.at(-1) == 42 ? 0 : 2;
}
```

Use an application value type with a distinct default nil state when the
script must distinguish nil from zero. This example uses integers and never
tests for nil. Keep the event names, table and context objects alive while
their bindings are in use. Lookup compares names exactly and selects the first
match. Apply any event naming convention before lookup.

## API mapping

The following inventory groups API names found by static inspection of a
native port's C++ call sites and binding sources. Declarations, optional
diagnostics and alternate build paths can occur in the same sources. The
table describes migration choices. It gives no execution frequencies or
claim of binary compatibility.

| Lua 5.0 calls | Native path or retained behavior |
| --- | --- |
| `lua_gettop`, `lua_settop` | `top()` and `setTop(i)` count values in the current frame. Growth fills with `T{}` |
| `lua_pushvalue`, `lua_insert`, `lua_remove` | `pushValue(i)`, `insert(i)` and `remove(i)` operate on ordinary stack slots |
| `lua_pushnil`, `lua_pushnumber`, `lua_pushboolean`, `lua_pushlightuserdata` | `push(value)` accepts an application value. The adapter supplies its tag and lifetime |
| `lua_pushstring`, `lua_pushlstring`, `lua_pushfstring`, `lua_concat` | Keep Lua string interning, formatting and concatenation, or supply owned native strings with explicit byte lengths |
| `lua_pushcclosure`, `lua_settable`, `lua_gettable` | A static `Binding` and `find` cover named native events with a context pointer. The runtime handles live global assignments, tables, captured values and metamethods |
| `lua_call`, `lua_pcall` | `call` supports synchronous native callbacks and result adjustment. Protected Lua invocation, yields and error objects stay in the runtime |
| `luaL_ref`, `lua_rawgeti` | `HostRefs::retain`, `get` and `release` cover private non-nil host values. Keep the Lua registry for Lua-owned values |
| `lua_rawget`, `lua_next`, `lua_getmetatable`, `lua_setmetatable` | Retain dynamic indexing, iteration and metatable dispatch |
| `lua_type`, `lua_isnumber`, `lua_isstring`, `lua_isuserdata`, `lua_equal` | The runtime supplies type tests, coercions and equality. In a native handler use the application's value rules |
| `lua_tonumber`, `lua_tostring`, `lua_toboolean`, `lua_touserdata` | Keep Lua conversions whenever implicit numeric or string conversions, truthiness or pointer identity matter |
| `luaL_checktype`, `luaL_checklstring`, `luaL_error`, `lua_error`, `lua_atpanic` | Retain argument errors and protected error propagation. A negative native callback result indicates failure only |
| `lua_newuserdata`, `lua_getgccount`, `lua_getgcthreshold`, `lua_setgcthreshold`, `lua_close` | Retain Lua allocation, finalization, garbage collection and state teardown |
| `luaL_loadbuffer`, `lua_load` | Use the runtime for dynamic chunks or bind a previously compiled bank through a port-specific loader |
| `lua_getstack`, `lua_getinfo`, `lua_sethook` | Retain Lua debugging and tracing. Host frames have no Lua source positions |

The source inventory also contains private implementation helpers for stack
growth, string creation, table lookup, concatenation and errors. They belong
to the matching Lua implementation. This header does not expose them.

## Frame and reference rules

- Stack indices start at 1. The top value has index −1. Zero, pseudo-indices
  and missing entries return a null pointer from `at`. `setTop(-2)` pops one.
- Capacity covers all active frames. `call` takes the last argument count
  values as a new frame. The callback returns the number of values at the
  top to keep. Use `Stack::allResults` to keep all of them. Fixed counts
  truncate excess values and add nil slots for missing results.
- An invalid request leaves the stack intact. Once a callback runs, it consumes
  its arguments. A negative result or a count above the frame size fails the
  call and discards the frame. Keep callbacks synchronous and nonthrowing.
  Values must have nonthrowing default construction and copy operations.
- `HostRefs<T, N>` stores copies. IDs begin at 3. A full table returns
  `noRef`. Release invalidates the ID and permits immediate reuse. Never
  use a stale ID or treat an ID as a reference in a different table.
  The adapter must handle nil separately. The table does not root Lua values.

The [host contract](../tests/lua50_host.hpp) covers nested calls, missing
bindings, stack bounds, failure cleanup, result padding and reference reuse.
