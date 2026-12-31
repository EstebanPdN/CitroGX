# CitroGX 1.1 validation

Use these checks to compare a port with and without each change. All public fixtures are
generated. The port builds below used separate local source trees and dependencies.

## Build from a clean checkout

Use CMake 3.21 or later, Ninja, Python 3.9 or later, a C++20 compiler and the devkitPro
3DS toolchain. Put picasso and devkitARM on PATH. Build the host first to make the N64 sample.

```sh
cmake -S . -B build-host -G Ninja -DCITROGX_HOST_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-host
ctest --test-dir build-host --output-on-failure --no-tests=error
python3 -IB tests/docs.py
python3 -IB tests/examples.py build-host/host
build-host/fast3d build-host/shapes.bin build-host/shapes.inc
cmake -S . -B build-3ds -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake" \
  -DCITROGX_N64_FIXTURE="$PWD/build-host" -DCITROGX_3DS_CONTRACTS=ON \
  -DCITROGX_DEVICE_TESTS=ON -DCITROGX_HD=ON -DCITROGX_RASTER_TEST=ON
cmake --build build-3ds
```

| Switch | Effect |
|---|---|
| `CITROGX_HOST_TESTS` | Runs the portable tests and host tools. Picture tests require picasso. |
| `CITROGX_EXAMPLE` | Builds the player-facing examples. Defaults on for a top-level build. |
| `CITROGX_HD` | Builds the optional `CitroGX::HD` archive. Defaults off inside a port. |
| `CITROGX_RASTER_TEST` | Builds the C SNES and raster tests. |
| `CITROGX_3DS_CONTRACTS` | Builds the ARM contracts and Lua callback comparison. |
| `CITROGX_DEVICE_TESTS` | Adds the private-pass, script and throughput programs. With HD it adds the sunlight and queue-owner checks. |
| `CITROGX_N64_FIXTURE` | Directory containing both outputs from the host Fast3D example. |
| `CITROGX_SHORT_QUEUE` | Uses two core command lists. Saves 1,280 KiB at the default list size. |
| `CITROGX_SCALAR` | Uses reference material, uniform and palette paths. Define it consistently for an application that includes the headers outside CMake. |

The [workflow](../.github/workflows/checks.yml) builds both queue sizes and checks the
N64 link. The native ELF must contain `citrogx::n64::draw` and no `fast3d::` symbol.
Run `python3 -B docs/book/build.py --check` with the book requirements installed to
parse the chapters and check the listings without printing a PDF.

## Results on the integration tree

- 62 CTest targets passed on the build computer, in a Release build and in a separate
  AddressSanitizer and UndefinedBehaviorSanitizer build. All five host examples passed. The tests
  include 96 combinations of light, shadow, filtering and resource choices.
- The HD painters write the two command lists of a step in one walk. Seven `hd_pairs` configurations
  compare them with two lists that were written one at a time, for 200 generated scenes each.
- The new N64 converter and the version before the review gave the same files for the 1,512 lists and
  987 images of the Super Mario 64 port.
- All 46 book chapters and appendices parsed with source listing checks.
- The full 3DS configuration produced 21 programs. The table lists what to look for in
  embedded Azahar. The panel did not report a version number.

| Programs | Observation |
|---|---|
| `triangle`, `cube`, `materials`, `effects` | Vertex colors, checkerboard, six materials and all three effects scenes. The host compares the cube with and without B. |
| `dual_screen`, `n64` | The radar touch moved and paused the moon. A resumed it. The N64 example showed both triangles and retained the lower swatches. |
| `canvas`, `gba_native` | Seven Canvas groups passed, including uploads below the size of a transfer. All GBA groups passed, including the GPU pixel comparison. |
| `raster`, `snes` | Both raster displays showed success. All nine SNES groups passed. Audio uses generated samples. |
| `quads`, `snes_train` | 226 of 226 probes and 96,000 of 96,000 pixels per eye. |
| `contracts`, `lua50_benchmark` | Zero ARM contract failures, including 4-bit and 8-bit DS text. All callback totals matched across seven rounds of 65,536 calls. |
| `doom_native`, `offscreen` | Branches, ACSe match and resume, opacity, masks, retained plane and layers passed. The LCD stayed unchanged with both queue sizes. |
| `lighting`, `hd_device` | Compact, automatic and restart passed. Two 40-step runs each processed 38 sun steps with no lost draws. Lamp output changed. The second run did not reduce available linear memory. A session that held a picture for 600 refreshes stopped in 50 ms. Late calls and old depth questions had no effect. |
| `ownership` | Two rounds switched between five queue owners. A second start was rejected, and a mismatched shutdown kept the current claim. |
| `throughput_scalar`, `throughput` | All four checksums matched. See the measurements below. |

## ARM11 comparison

The optional [ARM11 runner](../tests/arm11.py) uses devkitARM GCC 16.1.0, Python and
Unicorn 2.1.4 with the ARM11 MPCore CPU model. Run `python3 -IB tests/arm11.py`.
It builds [the same translation unit](../tests/arm11.cpp) with and without
`CITROGX_SCALAR` at -O2 and -O3. It checks all 65,536 signed halfword patterns in each
color position, 1,664 randomized and boundary material tables, both legal halfword
alignments, palette conversion in place, output guards and 1–96 uniform rows. For each
row count the runner checks all four input alignments and a one-word-short buffer.

| Operation | Scalar slots at -O2 | Selected slots at -O2 | Choice |
|---|---:|---:|---|
| Core material, no derived channels | 256 | 72 | Pack pairs with PKHBT and PKHTB, extract with UXTB16 and clamp with USAT16. |
| HD material, no derived channels | 245 | 64 | Share the same register packer. |
| 96 aligned WZYX rows | 1,353 | 487 | LDMIA and STMIA for complete rows. Use memcpy for an unaligned base. |
| GBA palette, 256 entries | 3,078 | 1,432 | Two 16-bit lanes in C. Keep transparent entry zero. |
| SNES palette, 256 entries | 7,178 | 4,106 | Precompute every 5-bit channel at every brightness in a 512-byte table. |

Slots include predicated instructions. They measure executed code, not memory latency.
A first SNES candidate took 7,945 slots during a fade and was discarded. The selected
table took 4,106 both during fades and at full brightness. The C RGB5 plane path keeps
its distinct biased conversion.

The [on-device timer](../tests/throughput.cpp) uses one warm-up and nine timed batches
of 512 calls. The same pair of programs can be run on hardware. These are **emulated
system ticks per call** from one local run. The material workload alternates zero and
four derived terms. Use the output hashes to identify an invalid comparison.

| Routine | Scalar min / median / max | ARM11 min / median / max | Output |
|---|---|---|---|
| Material | 125 / 125 / 125 | 64 / 64 / 64 | B7350D67 |
| 96 rows | 344 / 344 / 344 | 280 / 280 / 280 | 7971F573 |
| GBA | 941 / 941 / 952 | 435 / 435 / 446 | F2C65344 |
| SNES | 3,163 / 3,163 / 3,174 | 1,371 / 1,371 / 1,382 | BEA151D1 |

## PICA200 trade-offs

Canvas writes position directly, removing a redundant MOV. On N64, the original upload
has 110 words. The optional eight-entry specialization has 362. Each selected path
removes four to six instructions per vertex, including control flow and padding. The
software PICA200 compared all 96,000 upper and 76,800 lower pixels between the two
implementations. The generated paths use the same arithmetic in the same order.

The core scene upload takes 510 of 512 words. The alternate standard, enhanced and
lamp tables use 481, 505 and 484 respectively. Only one table is uploaded per list.
Use small uploads when vertex work is light. Measure the trade-off when a scene has
many vertices.

## Source port compatibility

These are local ARM compile and ELF link checks. They reused each port's own generated
inputs and dependencies. They do not establish playthrough parity or timing on hardware.
The private inputs, resulting games and diagnostic files stay outside this repository.

| Consumer | Integration exercised |
|---|---|
| A Link to the Past | Raster, SNES transfers, planes and audio. 92 consumer translation units. |
| The Minish Cap | Canvas, native GBA batches and the C API. 707 units. |
| Starwing | Ordered geometry and the SNES C++ API. 20 units. |
| SM64DS | Direct DS modules and shared submission. 2,905 units. |
| Mario Kart 64 | Native N64 graphics and game archives. 245 units. |
| Super Mario 64 | The host converter linked the complete Fast3D library. It exported 1,512 lists and 70,219 triangles. The native ELF linked with the resulting data. |
| Wind Waker | The optional renderer linked with the local port based on `1c36fdb`. 940 units rebuilt without the old profile data. |
| Worms 3D | Both native and IR passes compiled 4,778 units. The Lua compiler generated 1,281 bodies for 113 source scripts. The port linker reported zero undefined symbols and zero duplicates. Its existing stub inventory remains. |
| Legend of Doom E5 | Short queue and native GZDoom adapter. All 424 units compiled. The final ELF checker confirmed 1,319 shared native bodies. |

## What still needs a console

Measure Old and New 3DS separately in the same scenes. Exercise HOME, lid sleep,
low-memory fallback, recovery during transfers, prolonged stereo use and audible output.
Record build and GPU time, late refreshes, peaks and memory after repeated restarts.
None of the emulator measurements above establishes a physical frame-rate improvement.

Also draw `canvas` and `offscreen` on a console. Their small uploads use the copy unit, because notes
of the 3dbrew wiki and the code of two other projects give a minimum output of 64 × 64 pixels for the
display transfer unit. An emulator does not have this limit. We did not measure it ourselves.
