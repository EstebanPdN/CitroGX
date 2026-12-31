# The interface

![Three planes in a stack: a scene, its panels and its letters](img/open-32.svg)

**The interface covers a small part of the screen, but it has many rectangles. Put the letters on one page and the rectangles in one draw.**

In [Figure 32.1](img/tp-ui-after.jpg), Rusl speaks to Link. The scene has 373 draws. The window and the black bars add 82 draws, and they cost 5.5 ms of GPU time.

| The scene | With the interface |
|---|---|
| ![A man with a sword on his back, in the woods](img/tp-ui-before.jpg) | ![The same man between two black bars, with a window and two lines of text](img/tp-ui-after.jpg) |

*Figure 32.1. The scene Dusk of Twilight Princess.*

## Six layers

[Figure 32.2](img/tp-ui-letters.jpg) shows each layer alone. The game draws them in the order of the numbers, from the back to the front.

| 1. Bars | 2. Box | 3. Glow of the letters |
|---|---|---|
| ![Two black bars, at the top and at the bottom](img/tp-ui-bars.jpg) | ![A dark box with thin curved lines at its sides](img/tp-ui-box.jpg) | ![Two rows of soft yellow points](img/tp-ui-glow.jpg) |
| **4. Shadow of the letters** | **5. Letters** | **6. Buttons** |
| ![Two lines of black text](img/tp-ui-shadow.jpg) | ![The same two lines in white, with three words in red](img/tp-ui-letters.jpg) | ![The word Next and a green button](img/tp-ui-button.jpg) |

*Figure 32.2. The layers on a violet ground. They use the blend `Over` and do not test the depth.*

The next table gives the cost of each layer.

| Layer | Rectangles | Draws | Pixels | GPU time |
|---|---:|---:|---:|---:|
| Bars | 4 | 1 | 28,000 | 0.23 ms |
| Box | 17 | 17 | 62,498 | 1.38 ms |
| Glow of the letters | 50 | 50 | 61,142 | 2.92 ms |
| Shadow of the letters | 61 | 2 | 11,112 | 0.21 ms |
| Letters | 61 | 2 | 11,136 | 0.22 ms |
| Buttons | 25 | 10 | 4,475 | 0.56 ms |

*Table 32.1. The console measured each draw alone, with its own command list ([Chapter 10](10-cost.md)).*

The glow has fewer rectangles than the letters, but it costs 13 times more in this test. Its pixels cost only 0.3 ms. The cause is the number of draws, because 50 lists of 58 µs are 2.9 ms. In the game, the draws share a list, and each one costs less. But the CPU also writes the state of a draw 50 times.

## One page, one draw

A draw can have many rectangles if they use the same images, the same material and the same state. Thus a game puts all its letters on one page. The page of Twilight Princess has 512 × 512 texels.

The file `text.hpp` of the examples puts the box and the button on the same page. [Figure 32.3](img/cg-ui-page.jpg) shows it.

![A page with the letters of a small font in rows. A round box and a disc are below them](img/cg-ui-page.jpg)

*Figure 32.3. 95 letters in cells of 16 × 16 texels. The program calculates each texel when it starts.*

The number of a character selects its cell. A letter is only as wide as its columns, thus the text is not a grid:

```cpp examples/scenes/text.hpp
            const float last = lastColumn(kLetters[n]), width = std::ceil(4 + kPoint * last);
            const float s = float(n % 16 * 16), t = float(n / 16 * 16);
            quad(x - 2, y - 2, width, 16, s, t, width, 16, color);
            x += std::ceil(kPoint * (last + 2));
```

With this page, a full window is one draw. The next figure shows a window and its rectangles.

| The window | Its rectangles |
|---|---|
| ![A robot in a cave. Its window says: This mist is only 64 squares, and this window is one draw](img/cg-ui-window.jpg) | ![The window with a colored line around each letter and around the parts of the box](img/cg-ui-quads.jpg) |

*Figure 32.4. 71 rectangles, 284 vertices, one draw.*

The program calls the engine for each rectangle, and it does not collect them. The engine compares the surface and the pose with the last draw. If they are the same, it adds four vertices to that draw:

```cpp src/render.cpp
    if (e && record().isLast(e) && e->surface == surface && e->pose == pose && e->flags == flags &&
        e->stride == stride) {
        e->count += 4 * count;
    } else {
```

This rule has a result for the order. A different image between two letters starts a new draw. Write all the text of a window first, and draw its pictures after that.

A box of any size also comes from one small image. [Figure 32.5](img/nine-parts.svg) shows the method.

![A small round box in nine parts, and a long box with the same corners](img/nine-parts.svg)

*Figure 32.5. A box is nine rectangles of the same draw.*

## Two colors from one image

A letter is light and has a dark border. Thus the player can read it on each ground. One image holds the two shapes in two channels, as [Figure 32.6](img/cg-ui-mix.jpg) shows.

| Red: the letter | Alpha: the letter and its border | The two colors |
|---|---|---|
| ![White letters on black](img/cg-ui-red.jpg) | ![The same letters, thicker](img/cg-ui-alpha.jpg) | ![White letters with a dark border on violet](img/cg-ui-mix.jpg) |

*Figure 32.6. The vertex color gives the light color. A constant gives the dark color.*

One stage mixes the colors:

```stages
RGB = mix(C0, vertex, red of image 0)   A = alpha of image 0 × vertex alpha
```

*Figure 32.7. The material of the page.*

In Twilight Princess, the letters, their glow, the box and the buttons use one material of this type. Only the image and the two colors change. [Figure 32.8](img/tp-word-all.jpg) shows the first word in parts.

| Glow | Shadow | Letters | Together |
|---|---|---|---|
| ![Soft yellow points](img/tp-word-glow.jpg) | ![Black letters](img/tp-word-shadow.jpg) | ![White letters with a gray border](img/tp-word-letters.jpg) | ![White letters with a shadow and a yellow glow](img/tp-word-all.jpg) |

*Figure 32.8. The shadow is the same text again, in black. It is one pixel lower and to the right.*

## Full pixels

The positions of an interface are pixels. One matrix changes them to the space of the screen:

```cpp examples/scenes/text.hpp
        constexpr float screen[4][4]{{2.f / 400, 0, 0, -1}, {0, -2.f / 240, 0, 1}, {}, {0, 0, 0, 1}};
        gx::flat(screen);
```

Put each rectangle on full pixels, and use one texel for one pixel. Then the center of a pixel is the center of a texel, and the filter changes nothing. [Figure 32.9](img/cg-ui-half.jpg) shows what occurs if the position has a fraction.

| On full pixels | Half a pixel lower and to the right |
|---|---|
| ![The words one draw in sharp pixels](img/cg-ui-whole.jpg) | ![The same words in soft gray pixels, with a dark point below the letter d](img/cg-ui-half.jpg) |

*Figure 32.9. The pixels of the console, × 11.*

The filter mixes four texels for each pixel, thus the letters lose their contrast. It also reads the first row of the next cell. This is the dark point below the letter *d*. Keep one empty texel between the cells of a page that moves or changes its size.

## One list for many images

Some parts of an interface have different images: hearts, buttons, a map. They cannot be one draw, but they can be in one command list. [Figure 32.10](img/tp-play-quads.jpg) shows the interface of the scene Spring.

| The scene | The interface | One color for each draw |
|---|---|---|
| ![A rider on a horse and a child near a spring, with a map and buttons](img/tp-play-scene.jpg) | ![The map, hearts, buttons and words alone](img/tp-play-layer.jpg) | ![Rectangles in many colors. The largest one is the map](img/tp-play-quads.jpg) |

*Figure 32.10. 125 draws with 150 rectangles and 24 images.*

This list costs 1.6 ms, which is 13 µs for each draw. With 125 lists, the formula gives 7.2 ms. CitroGX puts all draws of a picture in one list ([Chapter 17](17-device.md)).

The map is one rectangle, but it covers the most pixels: 16,472. The alpha test removes 79 % of them. A map with a shape of triangles costs less.

## Use the same words again

An interface changes less frequently than the scene. In an early version of the Twilight Princess port, the CPU used 23 ms for the interface of one picture. The current port records the command words and sends them again for the next three pictures. Thus three of four pictures do not do this work.

Two conditions are necessary:

- The images stay in memory until the GPU completes the last picture that uses the words.
- After a change of the target or of its size, the port records new words.

CitroGX has no function for this. With pages and with joined rectangles, an interface has only a small number of draws.

## Position in the frame

Draw the interface after all effects of the full screen. If it comes before them, the letters get a glow from [Chapter 26](26-bloom.md) and move with the hot air of [Chapter 30](30-refraction.md). The interface is also equal in the two pictures of a step, thus no middle position is necessary.

The next table lists the usual faults.

| Fault | Cause | Correction |
|---|---|---|
| The letters are soft | The position has a fraction | Use full pixels |
| Parts of other letters appear | The filter reads the next cell | Keep an empty texel between the cells |
| A box has a line around it | The transparent texels have a different color | Give them the color of the edge |
| Text goes behind an object | The draw tests the depth | Use `NoDepth` |
| The interface costs much time | One draw for each rectangle | Use one page |

*Table 32.2. The first three faults come from the filter of the texture unit.*

## Two screens

Open GSP with `gfxInit(GSP_BGR8_OES, GSP_BGR8_OES, false)`. Use `startDual()` and check that it returns true. Do not call `consoleInit()` or swap the buffers yourself. For a text console, use the single-screen example in [Chapter 12](12-first-triangle.md).

Each step starts on the top LCD. Call `selectScreen(Screen::Bottom)` inside the step. If it returns true, the next draw goes to the bottom LCD. Each selection sets the full viewport and scissor, an identity camera and no zone. Use this projection for touch coordinates in pixels.

```cpp
constexpr float panel[4][4]{
    {2.f / 320, 0, 0, -1}, {0, -2.f / 240, 0, 1}, {}, {0, 0, 0, 1}};
gx::flat(panel);
```

The top left pixel is (0, 0). The last pixel is (319, 239). Read the stylus with `hidTouchRead()`. The [orbit example](../../examples/dual_screen/main.cpp) uses the direction from the center of the panel.

Use `clearColor()` for the initial color of each screen. Both screens start clear, even if you draw on only one. You can switch back with `selectScreen(Screen::Top)`. Each LCD keeps its own depth and marks. The two cameras can use the same slot. They have separate history for the middle picture.

`readPicture()`, `readMarks()` and `askDepth()` use the selected LCD. The final captures use `capture()` for the top and `captureBottom()` for the bottom. Wait for the last presentation with `awaitLatest()` before you capture a stationary pair.

Use `copyPicture()`, `keepPicture()`, `silhouette()` and `post()` on the top LCD. The engine ignores these commands on the bottom LCD. End a silhouette pass with `picture()` before you select a screen. Mist on the lower LCD uses the direct path.

A map or a menu that seldom changes does not need `startDual()`. After `start()`, call `lowerScreen()` one time inside a step, draw the panel, and call `upperScreen()`. Set the camera after each of the two calls. The lower LCD shows 320 × 240 RGB565 pixels, and it keeps its picture in all steps without this call. Use it at most in every second refresh. If only the lower screen changes, call `keepUpper()`, and the upper LCD also keeps its picture. Do not make copies or depth questions on this lower screen.

<!-- navigation -->

---

[← Mist and particles](31-mist-and-particles.md) · [Contents](README.md) · [The woods in layers →](33-woods.md)
