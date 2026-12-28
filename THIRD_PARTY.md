# Origin and dependencies

## Renderer

EstebanPdN developed the renderer for Nintendo 3DS ports. The Twilight Princess port established the native draw path. The Wind Waker port introduced the interface that the Skyward Sword port adapted.

CitroGX 1.0 uses the [renderer and shader tools from that port](https://github.com/EstebanPdN/skyward-sword-3d/tree/8b5ee3c121bf44e503df060b20cad5801f7af357). The extraction changes the namespace, build, validation, memory management and public documentation. It excludes the game, the GX compatibility layer and disc conversion tools.

## External components

| Component | Use | Distribution |
| --- | --- | --- |
| [libctru](https://github.com/devkitPro/libctru#license) | GSP, memory, threads and shader setup | The examples link the library. Its source stays in devkitPro. |
| [devkitARM](https://devkitpro.org/wiki/Getting_Started) | Cross compiler and runtime | The compiler is external. |
| [picasso](https://github.com/devkitPro/picasso) | Vertex program assembler | Build tool only. |
| [3dsxtool](https://github.com/devkitPro/3dstools) | 3DSX output | Build tool only. |
| [ReportLab](https://pypi.org/project/reportlab/) and [svglib](https://pypi.org/project/svglib/) | PDF layout and SVG input | Documentation tools only. |

The examples generate their geometry and colors. The captures show those examples in Azahar. EstebanPdN supplied the CitroGX logo. The [MIT license](LICENSE) applies to the CitroGX code and documentation. External components retain their own terms.
