# Contribute to CitroGX

## Bring a change from a port

1. Reproduce the issue with generated data.
2. Add a test that fails on the current version.
3. Move the shared fix into CitroGX. Keep game formats, paths and workarounds in the port.
4. Run the host tests. Build both 3DS examples.
5. Check the affected draw in the example and the source port.
6. Update the public header, the manual and the changelog.

Name the port revision in the pull request. Describe the input, the expected result and the result before the fix. Exclude game data, proprietary SDK files, saves and memory dumps.

## Run the host tests

Use a C++20 host compiler and Python 3.9 or later. The tests use generated inputs.

```sh
cmake -S . -B build-host -G Ninja -DCITROGX_HOST_TESTS=ON
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

The C++ tests check memory, geometry, materials, textures and command words. The Python tests check shader paths and rejection cases. The [3DS build](README.md#build-from-source) checks the assembled shaders.

## Review a graphics change

Use one camera, pose and input sequence for both builds. Check edges, depth, alpha and motion. Pause and resume. Check exit with pending work. Record the device or emulator version. Report any missing test.

For timing comparisons, keep the same console model, scene, rate and sample duration. Record build time, GPU time, repeated refreshes and peak values. Separate emulator results from hardware results.

## Edit the manual

Use short English sentences. Use one term for each concept. Give one action per step. Describe the input, ownership, limits and result of each interface.

Edit [manual.md](docs/manual.md). Build the PDF from the repository root in a Python environment with ReportLab 4 and svglib.

```sh
python3 -m pip install 'reportlab>=4,<5' svglib
python3 docs/build_manual.py
```

Check the contents, bookmarks, source links, code blocks and page bounds. Keep the original SVG in [docs/brand](docs/brand).

## Make a release

Use a tag of the form `vMAJOR.MINOR`. Use a patch suffix for fixes. Document changes to the API and the data format separately. Increase the data version for incompatible record changes. Give the conversion steps.

Update the version and tagged links. Build from a clean checkout. Run the host tests. Verify each example. Attach the PDF, both 3DSX files and their SHA-256 checksums. Download the files and verify the checksums before you announce the release.
