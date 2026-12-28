# Two pictures for each step

![Three planes with a cube on each one. The cube on the middle plane is red](img/open-18.svg)

**A game with 30 steps each second can show 60 pictures. The engine calculates the picture between two steps.**

## The picture in the middle

The LCD shows 60 pictures each second. Many games calculate their world only 30 times each second, because their code uses this rate. Then each picture stays for two refreshes, and a fast object moves in jumps.

The engine keeps the matrices of the last step and draws two pictures. The first one is the middle between the two steps. The second one is the current step. [Figure 18.1](img/cg-middle-middle.jpg) shows them for a robot that goes to the right and turns.

| Step N − 1 | Middle | Step N |
|---|---|---|
| ![The robot at the left. Its eye points to the left](img/cg-middle-before.jpg) | ![The robot in the middle. Its eye points to the camera](img/cg-middle-middle.jpg) | ![The robot at the right. Its eye points to the right](img/cg-middle-now.jpg) |

*Figure 18.1. The game calculates the left and the right picture. The engine calculates the one in the middle.*

The current step comes to the screen one refresh later than without the middle picture. This is a delay of 16.7 ms, and it is the only cost for the player.

## What the game gives

The engine cannot find the movement on its own. The game gives the last position, and this table shows how.

| Object | The game gives | The engine calculates |
|---|---|---|
| Model | Two matrices for each joint: `now` and `before` | The mean, with a correction |
| Camera | The same slot in each step | The mean of the eye and of the axes |
| Shape from the program | A movement for each vertex | The position minus one half of the movement |
| Color, light, texture | One value | The value of the current step |

*Table 18.1. The sources of the middle picture.*

Colors do not get a mean. For a light that changes in 33 ms, a picture in the middle is not necessary.

## The mean of two matrices

The mean of two positions is correct. The mean of two directions is not. An axis goes along a circle, and its mean goes along the straight line between the two ends. [Figure 18.2](img/middle-axes.svg) shows the difference.

![Three drawings of two arrows and an arc. In the second one, the middle arrow is too short. In the third one, it ends on the arc](img/middle-axes.svg)

*Figure 18.2. For a turn of 78°, the mean axis has 78 % of its length. The robot becomes smaller for one picture.*

The engine corrects the axes after the mean:

1. Keep the direction of the first axis and give it the correct length.
2. Remove the part of the second axis that points along the first one. Give it the correct length.
3. Calculate the third axis from the other two.

This is correct only for a matrix that turns and moves. A cloak with weights between two joints has other matrices, and the correction changes its shape. Thus the function does a test before it:

```cpp src/matrix.hpp
const auto rigid = [&](const Matrix& m, float scale2) {
    const float limit = .0002f * scale2;
    return std::fabs(dot(m, 1, 1) - scale2) < limit && std::fabs(dot(m, 2, 2) - scale2) < limit &&
           std::fabs(dot(m, 0, 1)) < limit && std::fabs(dot(m, 0, 2)) < limit &&
           std::fabs(dot(m, 1, 2)) < limit;
};
if (!rigid(a, aa) || !rigid(b, bb)) {
    return r;
}
```

The three axes must have the same length and must be at right angles. If they are not, the engine uses the mean with no correction. The mean axis is 8 % too short for a turn of 45°, and 29 % for a turn of 90°. Set `before` to a null pointer if such a model turns by more than 45° in one step.

## Vertices that move

Smoke, water and grass are new shapes in each step. They have no matrix that tells their movement. The vertex layout `MovingVertex` holds it in 8 bytes, in units of 1/32:

```cpp include/citrogx/render.hpp
struct Movement {
    std::int16_t x, y, z, zero;
};
```

The function `movement()` makes this value from the difference between two positions. The vertex program adds the movement multiplied by one constant. For the middle picture, the constant is −1/2. For the current picture, it is 0. Thus the two lists use the same vertices.

## Jumps

A film cuts from one camera to a different one. The mean of these two cameras is a position that nobody selected, frequently in a wall. The engine compares the cameras of the two steps. If the camera turns by more than 35° or moves by more than 800 units, the two pictures use the new camera.

For all other jumps, the game knows more than the engine:

- **A camera with a small jump.** Use a different slot for one step. A new slot has no last camera.
- **A model that appears or changes its position.** Set `before` to a null pointer.
- **A vertex that starts again,** such as a drop at the top of a fountain. Set its movement to zero. `movement()` also gives zero for a distance of 1,000 units or more.

## A large world

The vertex program calculates with 24-bit floats. They have 16 bits for the fraction. At 20,000 units from the center of the world, the smallest step of such a number is 0.25 units. A shape at this position moves in small jumps, and the jumps are different in the two pictures.

For models, the processor multiplies the matrix with the view in 32 bits, and the result is near the camera. For shapes from the program, use the origin of the engine:

1. Call `camera()`.
2. Subtract `origin()` from each world position.
3. Draw the batch with the pose `world()`.

The origin is the position of the camera, moved to the nearest multiple of 64 units.

## One picture or two

Two pictures cost two lists and two times the GPU work. If a picture uses more than 16.7 ms, the pair does not fit into the step, and the game becomes slow. The function `picturesForStep(0)` looks at the last pictures and selects one or two. [Figure 18.3](img/cadence-rule.svg) shows its rule.

![A scale of milliseconds with three limits: 14, 15.8 and 21 ms](img/cadence-rule.svg)

*Figure 18.3. The time of a picture selects the number of pictures. The first three areas use the mean of the last steps.*

The two limits, 14 and 15.8 ms, are different on purpose. A scene at 15 ms keeps its current rate. With only one limit, the rate changes again and again, and the player sees this better than a constant 30.

```cpp examples/scenes/play.hpp
const unsigned next = citrogx::refreshes() + 2;
citrogx::beginStep(citrogx::picturesForStep(0));
```

A step is always two refreshes. Thus the speed of the game stays the same with one picture and with two.

[Figure 18.4](img/tp-children.jpg) shows a scene of Twilight Princess that has sufficient time for two pictures.

![Link speaks to three children on grass between trees, in daylight](img/tp-children.jpg)

*Figure 18.4. The game calculates 30 steps, and the port shows 60 pictures. The GPU uses 20.1 ms for the two pictures of a step, and the step has 33.3 ms.*

<!-- navigation -->

---

[← The device](17-device.md) · [Contents](README.md) · [The texture cache →](19-texture-cache.md)
