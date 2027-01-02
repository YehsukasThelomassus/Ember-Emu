# Ember on Linux

**A preview.** GitHub builds it and tests it there. Nobody has played a game with it on a Linux PC with a Radeon card yet, so
there are no frame rates here and no promises. If you try it, please [tell us how it went](../../../../issues/new/choose).

## Get it

There is no Linux release yet. Two ways:

- **From a build run:** sign in to GitHub, open the newest green run of
  [ember-linux](https://github.com/YehsukasThelomassus/Ember-Emu/actions/workflows/ember-linux.yml) and download
  `ember-linux-x64-v3`. It holds an AppImage and a `.tar.gz` with the same program.
- **From source:** [`ember-linux.yml`](../../.github/workflows/ember-linux.yml) is the exact recipe (Ubuntu 24.04, Clang, ThinLTO).

To start the AppImage, make it executable first: `chmod +x Ember-*.AppImage`. On a Steam Deck or another system that starts in
Steam's gaming mode, add it to Steam as a non-Steam game from the desktop.

## What it needs

- A Radeon card with Mesa's RADV driver. Use a recent Mesa.
- A processor with AVX2. The package is built for x86-64-v3.
- glibc 2.39 or newer, as in Ubuntu 24.04. Older systems can build from source.

## What is the same, and what isn't

| | Linux |
| --- | --- |
| Emulation, Auto Setup, Performance Report, Settings History, Earlier Saves | The same code as on Windows |
| Mouse and keyboard in Ocarina of Time | Yes, over X11: X11 desktops, XWayland and Steam's gaming mode |
| Controllers | The same code. See [what was tested](CONTROLLERS.md) |
| Reading AMD Software's settings | No: that program is for Windows |
| Updates | Ember says that a new version exists and opens its page. It doesn't install it by itself |
| Profile-guided optimization | With the public Lichii profile for Linux, not one recorded from Ember |

## What was tested

On GitHub's machines, with every change: the unit tests, the same tests with Clang's checks for memory faults and undefined behaviour,
and the finished package, which has to start and to end when asked. The mouse play was tested against a real X server with simulated
input. These machines have no graphics card.
