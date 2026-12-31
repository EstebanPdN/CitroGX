# Native Doom integration

[Operation inventory](operations.md) · [CMake helper](../../cmake/CitroGXDoom.cmake) · [GPU copies and layers](../book/09-copies.md)

Use this optional adapter for a **fixed GZDoom 4.7.1 package**. It grew out of the Legend of Doom 3DS 2.0-E5 port. A regular CitroGX client can use the materials and map independently. It needs neither GZDoom nor the script compiler.

| Stage | CitroGX provides | The port provides |
|---|---|---|
| Build computer | [Manifest writer](../../include/citrogx/doom/gzdoom/manifest.hpp), [ZScript and DECORATE compiler](../../tools/doom/zscript.py), [ACS compiler](../../tools/doom/acs.py) | A trusted engine checkout, its host compiler, game archive and any target layout changes |
| ARM11 | [Binding and return helpers](../../include/citrogx/doom/native.hpp), [GZDoom hooks](../../include/citrogx/doom/gzdoom), generated C++ functions and continuations | Classes, registers, constants, memory management, engine calls, input, game state and sound |
| PICA200 | [World and screen materials](../../include/citrogx/doom/materials.hpp), [map passes](../../include/citrogx/doom/automap.hpp), layers, transfers and native command lists | Visibility, geometry, sorting, cameras, textures and the decision to redraw a layer |

The script compiler generates C++ control flow before the ARM build. At startup GZDoom still constructs target-specific class metadata, operands and constants. The binder matches a function once and publishes a native callback. During a call the generated body accesses typed operands at known indices. It uses C++ branches, calls and returns. There is no opcode dispatch loop in those bodies. A game action can call another bound function or an engine method. The GPU handles drawing, while ARM code runs game logic and submits graphics commands.

## 1. Prepare the inputs

Use the same engine revision, load order, definitions and game data for export and execution. The tested port started at `cb62272a4eabc0eae26e965f8344ea4f7834d129` with local 3DS changes. The hooks below assume its GZDoom ABI. A stock engine checkout needs integration work. The generator reads C++ implementations from the supplied sources. Only build trusted inputs. See [third-party material](../../THIRD_PARTY.md).

In the **host** build, include `<citrogx/doom/gzdoom/manifest.hpp>` in `vmbuilder.cpp`. Add an export option to `FFunctionBuildList::Build` after successful emission, before clearing the list. With a checked output file open, run this loop and check the final close.

```cpp
for (const auto& item : mItems) {
    if (item.Func->Variants[0].Implementation->VarFlags & VARF_Abstract) continue;
    if (!citrogx::doom::writeFunction(out, item.PrintableName.GetChars(), *item.Function))
        I_Error("Cannot export native function %s", item.PrintableName.GetChars());
}
```

Run the exporter with `-norun` and stop after export. Each JSON line contains a unique `name` and nonempty `code` array of unsigned 32-bit words. The low byte selects the operation. The writer also records register counts, argument count and maximum parameter count. Never copy host addresses into the ARM binary.

The optional layout JSON maps a function name to replacement rules. For example, `{"example":{"SLL_RI -> MUL_RK":[1]}}` describes a change in instruction selection at zero-based word 1. Confirm each change on the target. The generator checks the original sequence, relocates jumps and keeps both shapes. The port owns this file. Regenerate it when the compiler or data changes.

## 2. Generate the private includes

Use Python 3.9 or later. Run from the CitroGX root with the paths set to your own inputs. Omit `--layout` when no adjustment is needed.

```sh
python3 -IB tools/doom/compile.py \
  --engine "$GZDOOM" --manifest "$BUILD/lod_vm.jsonl" \
  --archive "$GAME_PK3" --layout "$ARM_LAYOUT" --out "$BUILD/native"
```

Alternatively, add the following after declaring the port's CMake target. Use CMake 3.21 or later. Produce the inputs independently of the final executable to avoid a dependency cycle.

```cmake
add_subdirectory(external/CitroGX)
target_link_libraries(port PRIVATE CitroGX::CitroGX)
include(external/CitroGX/cmake/CitroGXDoom.cmake)
citrogx_compile_doom(port
    ENGINE "${GZDOOM}" MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/lod_vm.jsonl"
    ARCHIVE "${GAME_PK3}" LAYOUT "${ARM_LAYOUT}"
    OUT "${CMAKE_CURRENT_BINARY_DIR}/native")
```

Omit both the keyword and its argument for optional `LAYOUT` or `OUT`. Output defaults to `<target>-native` in the current binary directory. The header-only binder uses C++17. The renderer uses C++20.

* `lod_zs_native.inc` contains typed methods, direct branches and a table of shared bodies.
* `lod_acs_native.inc` contains exact object matches and native entry points for scripts and continuations.
* `doom-coverage.json` records operation counts, function shapes, modules and entry counts. A failed conversion invalidates this receipt. Stop the build on any failure and never reuse stale headers.

## 3. Connect the ARM callbacks

1. Add a signed 16-bit `NativeReturnOperand` field to `VMFunction` and a public `void BindNativeBody()` to `VMScriptFunction`. Update all users of the affected structures together. Include [bind.inc](../../include/citrogx/doom/gzdoom/bind.inc) once in `vmframe.cpp` where the engine types, counters and error handlers are visible.
2. In `vmexec.cpp`, keep the register macros and typed helpers such as `DoCast`, `DoFLOP`, `FillReturns` and `SetReturn` in `VMExec_Unchecked`. Include [bodies.inc](../../include/citrogx/doom/gzdoom/bodies.inc) after these definitions. Exclude the checked executor, instruction loop, engine selector and JIT compilation from the target. Preserve the host compiler.
3. In the target's `FFunctionBuildList::Build`, after `VMFunction::CreateRegUseInfo()`, skip abstract entries as above and call `item.Function->BindNativeBody()` before publishing the functions. Simple returns bind to typed callbacks. The general matcher checks the operation sequence, every jump displacement and the result count of every call. Only operands and constants belonging to the target are used.
4. Route script calls through the bound `ScriptCall` pointer. Keep direct calls to native engine methods. Treat an unbound call as a fatal error. Remove lazy compilation and interpreter fallback. A caller may discard a result by providing a null destination, as the status bar does for `FlushNotify`.
5. In `p_acs.cpp`, include [acs_modules.inc](../../include/citrogx/doom/gzdoom/acs_modules.inc) after the behavior types. Remove stale entries from `NativeACSModules` on load and destruction. Before mutating the object, store each positive `MatchNativeACS(object, len)` result under its `FBehavior*`. In `DLevelScript::RunScript`, keep state checks and stack setup. Replace the interpreter loop with [acs_run.inc](../../include/citrogx/doom/gzdoom/acs_run.inc). Place `acs_native_done:` immediately before the existing cleanup.
6. Preserve suspended scripts' offsets across ticks. The generated switch selects a module and a checked entry or resume point. A delay exits the body until the scheduler resumes it. A line special such as `ACS_Execute` can also suspend the script that calls it. The generator makes a resume point after each `LSPEC` operation that leaves an empty stack. Modified objects and unknown running entries cannot execute through the native adapter.

The generator checks jump targets, call descriptors and ACS stack merges. The supported ACS format is compact enhanced ACSe. Indirect VM jumps, unsupported exception instructions and ACS function tables require additional work. The E5 build excludes FraggleScript. A new package needs a new export, conversion and verification. The inventory covers the operations observed in E5, without claiming support for every GZDoom version or mod.

## 4. Draw the world and both interfaces

Use `citrogx::doom` in the following examples. Both surface builders return an ordinary CitroGX `Surface`. Check the look, bind any texture to `image[0]`, and use `keepSurface` for a temporary surface. Keep textures alive for the whole step.

| Source draw | Native state |
|---|---|
| Sky, solid world and cutouts | `worldSurface(WorldMaterial)` selects depth tests, depth writes, mask rejection and fog. Draw the sky first. |
| Masked walls and sprites in full fog | The alpha test reads only the texture. The vertex alpha holds the fog, and it can be zero. |
| Translucent, additive and stencil sprites | Set `style` and `alpha`. The alpha test sees the mask before constant opacity is applied. Sort blended sprites back to front. |
| Canvas, Image, NoTexture and Normal | `screenSurface` selects a copy, modulated texture or vertex color with depth disabled. |
| Stencil, Opaque, Inverse and InvertOpaque | Keep the mask, ignore texture alpha or invert texture RGB as selected. |
| AlphaTexture | Combine the RGB channels with weights 77, 143 and 37, then apply the mask. |
| Overlay and blend equation | Supply a packed `0xAABBGGRR` overlay, a `BlendOp` and a `hand::Blend`. Equations include add, subtract and reverse subtract. |

For a 102 × 78 map, declare `constexpr CellMap cells{102, 78};` and check each allocation and draw.

1. When terrain changes, call `beginStep(1)` and `beginLayer(0)` and draw visible floor triangles into the top left of an unrotated 128 × 128 target. Finish the picture.
2. Call `beginLayer(1)` with a top-left 128 × 128 pixel camera. Call `cells.resolveColumns()` and finish the picture. This samples the center of each column from layer 0.
3. Restore the LCD camera. Call `cells.drawRows(31, 38, 2)` to sample the centers of the rows and draw at double size. Reuse layer 1 until the terrain changes. Draw moving markers separately.
4. Use `planeRows` for changed strips aligned to eight rows. Use `endOffscreenStep()` for a private menu readback. Respect the shared allocations described in [chapter 9](../book/09-copies.md). The port also uses the separate [paired LCD change](https://github.com/EstebanPdN/CitroGX/pull/2).

## 5. Check the result

Before stripping the ARM binary, run the following with devkitARM on the path.

```sh
python3 -IB tools/doom/check_elf.py "$BUILD/gzdoom.elf" \
  --coverage "$BUILD/native/doom-coverage.json"
```

The check requires the generated body numbers, native runner, ACS module table and CitroGX symbols. It rejects known VM, JIT and FraggleScript entry points. It assumes the E5 symbol layout. Inspect source selection too, especially the loop inside `RunScript`, which shares its enclosing symbol with the native version. A symbol check alone cannot prove the absence of every possible interpreter.

Follow [the test instructions](../../CONTRIBUTING.md) for standalone checks using synthetic inputs. Also test the port with its own data. Compare reference captures, map changes, menu input and memory headroom on both profiles. A passing script test does not measure touch latency or prove pixel parity.
