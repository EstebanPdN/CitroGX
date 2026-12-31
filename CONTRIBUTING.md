# Contribute to CitroGX

## Bring a change from a port

1. Reproduce the fault with generated data.
2. Add a test that fails on the current version.
3. Move the common part of the correction into CitroGX. Keep game formats, paths and special cases in the port.
4. Run the tests on a computer. Build all the examples for the 3DS.
5. Examine the draw in the example and in the port.
6. Update the comment in the public header, the book and the changelog.

In the pull request, name the revision of the port. Give the input, the correct result and the result before the change. Do not include game data, files of an SDK, saves or memory dumps.

## Run the tests

The tests use a C++20 compiler, CMake, Ninja, Python 3.9 or later, and picasso from [devkitPro](https://devkitpro.org/wiki/Getting_Started). Without picasso, the build has no picture tests.

```sh
cmake -S . -B build/tests -G Ninja -DCITROGX_HOST_TESTS=ON
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure
# With picasso, also check the five examples and invalid inputs.
python3 -IB tests/examples.py build/tests/host
```

| Test | What it checks |
| --- | --- |
| `gba_contracts` | C11 tests of the [GBA helpers](docs/gba.md) and generated control flow |
| `contracts` | Memory of a step, matrices, texture formats and register words |
| `snes_contracts` | Native operations shared with the Night train 3DS check |
| `shaders` | The paths through the vertex programs, and programs with a fault |
| `pictures` | Pixels of pictures from the software PICA200 |
| `doom_materials` | PICA200 state for the world, sprites and interface |
| `doom_converters` | Generation, relocation, rejected inputs and the ARM link contract |
| `doom_native` | Generated branches, matching, delay and resume |
| `dual` | LCD pairs, scissor edges, color and depth reads, allocation failure and restart |
| `snes` | Portable checks for tiles, objects, row effects, windows, affine sampling, transfers, audio and fixed overlays |
| `ds_controls`, `ds_geometry`, `ds_program`, `ds_sequence`, `ds_textures` | Build-time input validation and native output for [DS ports](docs/ds.md) |
| `screens` | The lower screen, layers, marks to go back to, depth questions and a second session |
| `seams`, `thin_band` | Open pixels between two shapes, and bands that are thinner than a pixel |
| `hd_*` | Light and shadow selection, bounds, casts, visibility, tile assignment and timing helpers |
| `hd_pairs_*` | The command lists of a full step, together and one at a time, for seven sets of options |
| `n64_paths` | Compare all eight vertex paths on both LCDs, sample a native mip pair and draw into a layer |
| `n64_pack` | Write a pack with its own tables, open it and reject a damaged one |
| `normals`, `shadows` | Painted geometry, caster coverage, overlay and ETC1 limits |
| `fast3d` and the other `n64_*` targets | Build-time conversion and paired texture handling |
| `lua50_aot`, `lua50_demo`, `port_inventory` | Native control flow, callbacks and operation inventories |

GitHub runs the test groups, the five host examples and the 3DS build on each push and pull request.
See [validation](docs/validation.md) for the complete build, portable fallback and hardware checklist.

For the ARM11 checks, configure the 3DS build with `-DCITROGX_3DS_CONTRACTS=ON` and build `contracts_3dsx`. Run `contracts.3dsx` and check the final failure count. The 3DS build also exercises the live libctru queue.

Run `canvas.3dsx` and `gba_native.3dsx` on a 3DS or in Azahar to check the GPU readbacks. Record the result of each row on the lower LCD.

Run `snes.3dsx` and `raster.3dsx` in Azahar for the GPU readbacks. See the [source-port guide](docs/snes.md).

Write a picture test for each fault that a player can see. Remove the correction and check that the test fails. Restore the correction and check that the test passes.

## Check a private pass on 3DS

Configure the 3DS build with `-DCITROGX_DEVICE_TESTS=ON`. Build and open
`offscreen.3dsx` in Azahar or on the console. With opacity 102, 0 and 255,
the RGB565 samples over green must be `64C0`, `07E0` and `F800`.
All three transparent holes must stay green. The visible background stays
blue. The test also compares the complete LCD captures before and after
the private step. It checks a small layer at 1× and 2× and checks an
interface texture across two partial updates. The last line must say PASS.

## Check native Doom scripts

The same device build produces `doom_native.3dsx`. Open it in Azahar.
Both branches must produce their expected value. A changed jump, a
changed object and an invalid resume offset must fail. A valid delay must
resume and terminate. The program prints PASS when all checks succeed.
Use [the integration guide](docs/doom/README.md) to test a port separately.
Keep new cases reproducible with synthetic inputs. Leave generated game code
and local layout files out of a pull request.

## Examine a change of the pictures

1. Use the same camera, pose and input for the two versions.
2. Compare edges, depth, alpha and movement.
3. Push HOME, go back and close the program while the GPU works.
4. Write down the model of the console or the version of the emulator.
5. Name each test that you did not do.

To compare times, use the same console, scene and duration. Write down the build time, the GPU time, the late refreshes and the peaks. Do not mix the times of an emulator and of a console.

## Edit the book

The [book](docs/book/README.md) is a folder of Markdown files. GitHub shows them, and a script prints them as one PDF with Chrome or Chromium.

```sh
python3 -m venv build/venv
build/venv/bin/pip install -r docs/book/requirements.txt
build/venv/bin/python docs/book/build.py --check
build/venv/bin/python docs/book/build.py
```

- The script writes `build/CitroGX-Engine-1.1.pdf` and numbers the figures and the tables. It also writes the contents and the links between the chapters.
- A code listing that names a file must match the lines in that file. If it is not, the script stops.
- `docs/book/draw.py` draws the diagrams, and `docs/book/art.py` draws the cover and the first page of each chapter.
- Use ASD-STE100 Issue 9 as a guide. Use one word for one meaning, and short sentences in the active voice.
- Give the source of each number. Appendix F names the five types.
- The tools that made the pictures of the two games read game data. Thus they are not in the repository.

## Make a release

1. Set the version and the date in `CMakeLists.txt`, `CHANGELOG.md` and the links. A change of the API and a change of the data format have separate entries.
2. Increase `native::kVersion` if an old file cannot load. Give the steps to convert it.
3. Build from a clean copy. Run the tests, and open each example.
4. Make a tag of the form `v1.1`. Use a third number for corrections.
5. Attach the book, the example `.3dsx` files and `SHA256SUMS`.
6. Download the files and compare their checksums before you announce the release.
