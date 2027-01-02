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
