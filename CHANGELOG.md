# Changes

## Unreleased

- Blend two shadow resolutions on opaque receivers and keep off-camera casters in the light window.
- Generate normals across draw matrices and approximate a directional light around a local origin.
- Limit the last level of tall ETC1 textures with the optional ImageGuardMip flag.
- Recompile callers for Surface::blendAlpha. Native asset format 3 stays unchanged.

## [1.0](https://github.com/EstebanPdN/CitroGX/releases/tag/v1.0) - 2026-12-27

- Record draws and submit PICA200 command lists from a worker thread.
- Draw meshes, batches and interface layers. Supply current and previous poses for interpolation.
- Define materials, texture coordinates, depth tests, stencil operations and screen copies.
- Measure build time, GPU time and display events.
- Build the triangle and cube examples without game data.

This release uses native data format 3. It excludes the GX translator and game-specific converters.
