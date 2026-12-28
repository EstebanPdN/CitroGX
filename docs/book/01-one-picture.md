# One picture

![Three planes: the record of the game, the list and the picture](img/open-01.svg)

**A 3DS shows 60 pictures each second. This chapter goes with one of them from the button to the screen and names each part of its path.**

The top screen has 400 × 240 pixels. It shows a new picture each 16.7 ms.[^1] In this time the processor moves the game and writes a list of commands. The graphics processor reads the list and draws. A copy unit moves the result to the memory that the screen reads. [Figure 1.1](img/tp-woods-large.jpg) is one result of this path.

[^1]: The LCD registers give 59.83 pictures each second: 268,111,856 Hz / 24 / 451 / 414. Source: 3dbrew, GPU/External Registers.

![Link stands on a path in a green forest. A man waits at a gate](img/tp-woods-large.jpg)

*Figure 1.1. A frame of Twilight Princess on the 3DS. Its list has 384 draws and 20,903 triangles. [Chapter 33](33-woods.md) shows them one after the other.*

## The path

The two games make 30 steps each second, and the screen shows 60 pictures. Thus each step gives two pictures. [Figure 1.2](img/timeline.svg) shows where the parts do their work.

![Four rows of blocks on one time line: game, list, GPU and screen](img/timeline.svg)

*Figure 1.2. The path of one step. The first picture shows the pose halfway between two steps. The second one shows the pose of the step.*

1. **Game.** The game reads the buttons and moves the world. It records each draw: which model, which material, which matrices.
2. **List.** A second thread changes the record into commands for the GPU. It removes all that the camera does not see.
3. **GPU.** The GPU reads the list. The first draw clears the target, and the other draws make the scene.
4. **Transfer.** The GPU keeps its picture in tiles of 8 × 8 pixels. The screen reads rows. A copy unit changes the order.
5. **Screen.** At the next refresh, the screen starts to read the new picture.

The parts operate at the same time on different pictures. The game gets more time, but the player sees the result of a button later.

## What the GPU does

The picture above is the result of seven types of work. The next figure gives the time of each one. The console measured the start and the end of each draw.

```bars ms
Sky                3.1
World              4.2
Figures            15.6
Shadows            11.3
Bloom and light    2.7
Interface          1.1
Transfer           0.6
```

*Figure 1.3. The GPU time of the frame. The console waited after each draw to measure it. Thus the sum is more than the time in the game.*

Two figures and their shadows cost more than the forest. The two men cover a small part of the screen. But they have most of the triangles, and each part of a body has its own draw. [Chapter 10](10-cost.md) gives the cost of a draw with six numbers.

## The hardware

This table gives the parts that make a picture.

| Part | New Nintendo 3DS | Work in this book |
|---|---|---|
| Processor | ARM11, 4 cores, 804 MHz | Game, record and lists |
| GPU | PICA200, 268 MHz | All draws |
| Main memory | 256 MB | Models, textures, lists |
| Video memory | 6 MB in two banks | Targets, small textures |
| Top screen | 800 × 240 pixels, 400 for each eye | The picture |
| Bottom screen | 320 × 240 pixels | Text or a second picture |

*Table 1.1. The parts of the console. An Old Nintendo 3DS has two cores at 268 MHz and 128 MB. The GPU is the same.*

The two games of this book come from the GameCube. The graphics processor of a GameCube has 16 combiner stages and eight textures for one draw. The PICA200 has six stages and three textures. This difference is the cause of most of the methods in Part III.

## The three limits

Each method in this book is a reply to one of three limits.

**Time.** At 60 pictures each second, one picture has 16.7 ms. At 30, it has 33.3 ms. The GPU and the processor each have this time, because they operate at the same time.

**Memory traffic.** The GPU waits for textures more than for arithmetic. A layer of plain pixels on the full screen costs 0.5 ms.[^2] The same layer with a large texture can cost five times more.

[^2]: Measured by the gc3ds project on a New Nintendo 2DS XL: 193 to 204 million pixels each second.

**Stages.** One draw can mix three textures in six steps, with 8 bits for each color. If an effect has more steps, it uses more draws.

> [!NOTE]
> The PICA200 has no pixel program. It has a set of units, and registers that connect them. Each effect in this book is one method to connect them.

<!-- navigation -->

---

[← About this book](00-about.md) · [Contents](README.md) · [Memory →](02-memory.md)
