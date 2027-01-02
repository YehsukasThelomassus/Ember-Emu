# Ember against Fritchii 6.5: first results

**Preliminary.** One place in one game, on one PC, on January 1, 2027. Ember was ahead in all four pairs, and the margin is
still uncertain.

| Mean of four passes each | Fritchii 6.5 | Ember | Difference | 95% interval |
| --- | --- | --- | --- | --- |
| Frames per second | 96.3 | 102.7 | **+6.8 %** | 0 to +14 % |
| Processor time per frame, all threads together | 79.0 ms | 73.7 ms | **−6.8 %** | −11.6 to −1.7 % |
| Slowest frame of a second, typical | 14.1 ms | 12.7 ms | −9.4 % | −21.5 to +4.5 %: not settled |
| Slowest frame of a second, worst 5 % | 24.7 ms | 22.4 ms | −9.4 % | −34.8 to +26.0 %: not settled |

Every pass, in the order they ran:

| Pair | Build | Frames per second | Slowest frame, typical | Processor threads used by other programs |
| --- | --- | --- | --- | --- |
| 1 | Fritchii 6.5 | 104.2 | 12.1 ms | 1.4 |
| 1 | Ember | 108.9 | 12.3 ms | 1.1 |
| 2 | Ember | 107.3 | 12.2 ms | 1.4 |
| 2 | Fritchii 6.5 | 98.5 | 13.8 ms | 2.0 |
| 3 | Fritchii 6.5 | 94.6 | 14.1 ms | 2.6 |
| 3 | Ember | 96.6 | 12.9 ms | 3.1 |
| 4 | Ember | 98.3 | 13.5 ms | 2.5 |
| 4 | Fritchii 6.5 | 87.9 | 16.5 ms | 3.6 |

## How it was measured

- **Builds:** the official Fritchii 6.5 package, and Ember at `626e045733` with the profile recorded from Ember itself.
- **PC:** Ryzen 7 5700X3D, Radeon RX 6950 XT, Windows 11.
- **Game:** *Ocarina of Time* 2.0.0, a small, undemanding place with about 580 draws a frame, in a 1920x1080 window with high
  refresh on.
- **A pass:** start the program, load the save, wait for the picture to settle, then turn the camera the same way for 45 seconds.
  One unmeasured pass of each build came first. A script does all of it.
- **Same settings:** both used the same settings files, and the script compared 218 settings from the two logs in every pass.
- **Same work:** draws per frame differed by less than 4 % between passes.

## What speaks against reading too much into it

- **The PC was not quiet.** Other programs took more and more processor time, and both builds slowed down over the test. The
  alternating order evens out a part of that, not all.
- **Four pairs are few.** The interval for the frame rate reaches down to zero.
- **It is an easy place.** Open areas with many more draws were not tested.
- **The frame rate was limited to 119.** We noticed this only after the test. Both builds had the same limit, and every pass
  stayed below it on average, but single moments may have reached it. That can hide a part of a difference. Later tests run
  without the limit.
- **First visits were not tested, and Fritchii should do better there.** Its shader recipes prepare shaders ahead. Ember may not
  use them, and the build tested here had nothing in their place. That preparation was switched off in Fritchii for this test, because it would have used the processor in the background.
- **We measured our own build.** Please [send your own comparison](../../../../issues/new/choose), also if it says the opposite.

# Ember's own changes, switched on and off

Ember against itself: the same build, the same settings, one change on or off. Four pairs of 45 seconds each, without a frame limit,
in the same place and on the same PC as above, on 2 January 2027 with the build of `dd2bdbb78a` unless it says otherwise. Nobody used the PC during the tests.

## Long frames when the camera turns (`FRITCHII_LAND_PACE`)

| Mean of four passes each | Off | On | Gain | 95% interval |
| --- | --- | --- | --- | --- |
| Frames per second | 117.1 | 117.5 | +0.3 % | no clear difference |
| 1% low | 77.5 | 81.9 | **+5.7 %** | +1 to +10 % |
| 0.1% low | 52.4 | 67.2 | **+28 %** | +14 to +44 % |
| Stutters a minute | 3.9 | 1.0 | | single passes: 3, 5, 5, 3 off and 3, 1, 0, 0 on |

On by default. A second change was part of this test, but by the program's own count it never acted, so it has been removed.

## No clear difference

- The upscaler in groups of 64 (`FRITCHII_UPSCALE_WAVE=64`). One pass of the other side was uneven (108 to 117 frames per second).
- Another program name for AMD's driver (`FRITCHII_VK_APP_NAME=Ember`), which has a hidden profile for "yuzu Emulator".

## Preparing shaders: Windows' newer memory heap

AMD's shader compiler takes its memory from the program's heap. With Windows' old heap, 16 threads waited for its lock most of the
time and kept only about 8 cores busy. Ember asks for the segment heap in its manifest. The same build with the old and the new heap,
two passes each, the same shaders in the same order, and a program name AMD's driver had not seen, so that its cache was empty
(build of `13682d759a`):

| Shaders ready 100 s after the start | Old heap | New heap | |
| --- | --- | --- | --- |
| Compute | 454, 445 | 1078, 1046 | **2.4 times as many** |
| Graphics, 97 % of the list | 906, 886 | 1500, 1439 | **1.6 times as many** |

Part of the gain is the start itself, which took 41 instead of 54 seconds here. Counted from the first prepared shader, it is 1.7 times for
compute and 1.3 times for graphics. The whole list for *Ocarina of Time* (139,078 pipelines, made in 86 seconds) still takes an
estimated two hours on this PC. "Play now" skips the wait.

Ember no longer prepares while you play. One preparing thread at the lowest priority, away from the processor cores of the GPU threads, took the
average from 118 to 90 frames per second in one test and to 106 in another, with more stutters. So it works on the "Preparing shaders" screen and
while the game is paused. `EDEN_NX2_PRECOMPILE_WHILE_PLAYING=1` brings the old way back.

In play there was no clear difference in four pairs: average, lows, processor time and memory are the same.

## What the game's visibility tests cost

The game asks the graphics card whether an object can be seen, and waits for the answer. As a limit of what could be gained, we let
Ember answer "visible" every time (`FRITCHII_OCCLUSION_VISIBLE=1`). That draws about 140 hidden objects more per frame, so it isn't
meant for playing. The 0.1% low rose from 58.0 to 67.7 and there were no stutters in four passes, against 1.9 a minute. The average
didn't change clearly, and the typical slowest frame of a second got worse, 11.6 against 10.6 ms.
