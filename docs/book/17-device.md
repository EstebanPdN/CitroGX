# The device

![Four lanes along time: record, list, GPU and LCD. Each block starts after the block before it](img/open-17.svg)

**The GPU does one job at a time. The device layer puts the jobs in a queue, starts each one and gives the completed picture to the LCD.**

## The jobs of a picture

A picture is not one job. The painter makes the lists, and the device adds the jobs before and after them. The next table gives all jobs of the engine.

| Job | Number for each picture | Unit of the GPU | Interrupt |
|---|---:|---|---|
| Copy new data to VRAM | 0 to 12 | Copy unit | `PPF` |
| Draw a command list | 1 to 8 | 3D unit | `P3D` |
| Copy the target to linear memory | 0 to 7 | Copy unit | `PPF` |
| Transfer the picture to the LCD buffer | 1 | Copy unit | `PPF` |

*Table 17.1. The jobs. A picture has one list, and one more for each copy to linear memory.*

At the end of each job, the GPU sends an interrupt. The handler starts the next job. The program does not wait, and the GPU stays without work for only some microseconds. [Figure 17.1](img/job-line.svg) shows two pictures of one step.

![A row of jobs for two pictures. A diamond marks the interrupt at the end of each job](img/job-line.svg)

*Figure 17.1. The jobs of two pictures between two refreshes. Black: a copy to VRAM. Red: the transfer.*

## The queue

The queue is a ring of 128 jobs with two counters: the next free position and the current job. Two threads use it. The worker adds jobs, and the interrupt handler removes them. The function `kick()` starts a job:

```cpp src/device.cpp
void kick() {
    if (gStalled || gWaiting || gHead == gTail) {
        return;
    }
    Job& j = gJobs[gTail % std::size(gJobs)];
```

It does nothing if the GPU has a job, or if the queue is empty. Thus the worker and the handler can call it at all times, and only one job runs.

The sequence for one picture is as follows:

1. The worker calls `submit()` with the lists. The device adds the jobs and starts the first one.
2. Each interrupt removes one job and starts the next one.
3. After the last list, `drawn()` becomes true for the step. The game can use its memory again.
4. After the transfer, the picture is ready for the LCD.

## Put many draws in one job

Each job has a start and an interrupt. The test mode of the Twilight Princess port shows their price, because it sends each draw as a job. The next table compares this mode with usual play in the same scene.

| Scene | Jobs in play | Time | Jobs in the test | Time |
|---|---:|---:|---:|---:|
| Dusk | 14 | 35.3 ms | 461 | 57.3 ms |
| Woods | 13 | 20.1 ms | 388 | 38.9 ms |
| Path | 15 | 27.5 ms | 389 | 45.1 ms |

*Table 17.2. The GPU time of one picture. Each job that is not necessary costs approximately 0.05 ms.*

Thus the engine closes a list only when it must: at the end of the picture, or before a copy to linear memory.

## Three buffers for the LCD

The LCD reads its picture 60 times each second, from top to bottom. If the transfer writes into the same buffer at that time, the screen shows parts of two pictures. The device has three buffers to prevent this. [Figure 17.2](img/lcd-buffers.svg) shows the life of a buffer.

![Five boxes in a row: free, fill, ready, next, shown. An arrow goes back from shown to free](img/lcd-buffers.svg)

*Figure 17.2. One LCD buffer goes through five states.*

With two buffers, the GPU must wait. One buffer is on the screen, and the other one waits for the refresh. The third buffer lets the GPU continue with the next picture. It costs 288,000 bytes of VRAM.

If the GPU is faster than the LCD, all three buffers become full. Then the transfer waits for the next refresh. This is the only wait in the queue, and it keeps the GPU at 60 pictures each second.

## Two transfers for one picture

With `startDual()`, each of the three slots holds one buffer for each LCD. The first transfer reserves a slot. The second transfer uses that slot, even if no other slot is free. Only the second completion makes the pair ready. At the top LCD refresh, the device requests both buffer changes together. It keeps the previous pair until GSP accepts both requests.

The bottom target has 320 rows of 256 texels. Color and depth each need 327,680 bytes. Each BGR buffer needs 320 × 240 × 3 bytes. The total increase is 1,346,560 bytes (1,315 KiB). The device keeps the last displayed buffer of each LCD when it stops. A later top-only run can advance the upper ring independently.

The counters in `numbers()` count one picture per pair. The transfer time includes both transfers.

## The time of a picture

The device reads the system clock at the start and at the end of each job. The function `numbers()` gives the sums for the picture that is on the screen. The next table gives the times.

| Member | Contents |
|---|---|
| `buildMs` | The time of the worker for the list |
| `gpuMs` | The time of the GPU for all jobs of the picture |
| `transferMs` | The part of the transfer in `gpuMs` |
| `late` | Refreshes that showed the last picture again |
| `peakBuildMs`, `peakGpuMs` | The longest times since the last reset |

*Table 17.3. The times in `numbers()`. For 60 pictures each second, the two times must stay below 16.7 ms.*

The two times do not add, because the processor and the GPU operate at the same time. Only the longer one sets the rate.

Do not measure a picture that you save with `capture()`. The processor reads this picture from VRAM, and the queue stops until the copy is complete.

## The time of each draw

The function `costs()` measures the draws one at a time. The device cuts the list after each draw and sends each part as its own job. Then it subtracts the time of an empty list.

```cpp
citrogx::costs([](const char* line) { std::fputs(line, log); }, 1);
```

The next picture writes one line for each draw into `log`. A line has the number of the draw, its microseconds and the model or the look. This is the method for all times of single draws in this book.

> [!NOTE]
> The parts have the real textures, targets and state. But the cut has an effect. In a full list, the GPU starts a draw before the last one is complete. The sum of the parts is thus larger than the time of the list.

Use the times to find the most expensive draw, and use `gpuMs` for the real time of the picture. In the dusk scene of [Chapter 8](08-tests.md), one draw of leaves uses 4.9 ms.

## A GPU that stops

An error in a list can stop the GPU. It sends no interrupt and gives no message. The device finds this with the clock. If one job continues for more than 4 seconds, the device reports a stop.

> [!CAUTION]
> Call `stopped()` after each wait. If it is true, do not write to the memory of the last steps and do not free it. A stopped GPU can continue to read it.

Before the device releases the threads that wait, it writes a report. The function that the game gave to `start()` gets each line. The report has these parts:

- The number of the picture and the type of the job.
- The interrupts that did not come.
- The last 24 events with their times.
- The command lists of the picture, if `keepLists()` has a function for them.

You cannot start the GPU again from the program. But the lists are sufficient to find the cause on a computer, as [Chapter 20](20-software-pica.md) shows.

There is one more cause: a program error can write into a list after `submit()`. The function `auditLists()` keeps a second copy of each list. After a stop, the report tells you if the two copies are equal.

## HOME and the lid

The player can push HOME or close the lid at each moment. Then the system saves VRAM and gets the GPU. A job that runs at this moment never sends its interrupt, and the device finds a stop some seconds later.

The engine gives a function to `aptHook()`. The system calls this function before it gets the GPU, and the function waits until all lists and transfers are complete:

```cpp src/render.cpp
for (const u64 start = svcGetSystemTick(); svcGetSystemTick() - start < SYSCLOCK_ARM11 / 4;) {
    if ((int(gBuilt - gStep) >= 0 && device::idle()) || device::stalled()) {
        return;
    }
    svcSleepThread(300'000);
}
```

The wait has a limit of 250 ms. It does not use an event, because the system can stop the thread that sends the event. The game has no work for this.

## Memory for lists

The engine has four lists of 640 KiB, or two with the short queue of [Chapter 2](02-memory.md#short-command-queue). The worker writes one of them, and the GPU can read the others. Before the worker uses a list again, it waits for the last job of its picture. The game does the same for its own memory with `waitDrawn()`.

This is the rule for all data in this engine: **memory is free when the last job that reads it is complete.** Not when the function returns, and not when the picture is on the screen.

<!-- navigation -->

---

[← The painter](16-painter.md) · [Contents](README.md) · [Two pictures for each step →](18-two-pictures.md)
