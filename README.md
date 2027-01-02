<!--
SPDX-FileCopyrightText: Copyright 2026 Ember contributors
SPDX-License-Identifier: GPL-3.0-or-later
-->

<p align="center"><img src="dist/ember.svg" alt="" width="140"></p>
<h1 align="center">Ember</h1>
<p align="center">A Nintendo Switch and Switch 2 emulator for Windows PCs with AMD Radeon graphics.<br>
An unofficial build based on Fritchii 6.5. A Linux preview exists, too.</p>
<p align="center">
<a href="../../releases"><b>Releases</b></a> ·
<a href="https://yehsukasthelomassus.github.io/Ember-Emu/">Website</a> ·
<a href="#troubleshooting">Troubleshooting</a> ·
<a href="docs/ember/PATCHES.md">What we changed</a>
</p>

Ember takes [Fritchii](https://github.com/Frizti/Fritchii) 6.5, which is tuned for *The Legend of Zelda: Ocarina of
Time*, adds a small set of reviewed fixes, and builds the result for one kind of PC instead of for all of them.

## What Ember focuses on

- **Mouse and keyboard, built in.** In *Ocarina of Time* 2.0.0 the mouse turns the game's own camera and aims, as in a PC
  game: raw movement, 14 speeds, optional acceleration. A ready-made key layout is one click away, and so are your old
  bindings. It is off until you turn it on: **Tools > Mouse and Keyboard**, or in Auto Setup.
- **Your controller, whichever it is.** Xbox, DualShock 4 and DualSense, Switch Pro Controller and Joy-Con, Switch 2 Pro
  Controller and Joy-Con 2, and anything else SDL knows. Motion aiming where the controller has a gyro, haptics and trigger
  rumble on the DualSense, and a controller that drops out comes back to the same player. Most of this is Lichii's work;
  [what we tested](docs/ember/CONTROLLERS.md).
- **Settings that take care of themselves.** On the first start, *Auto Setup* looks at your PC and offers Recommended, Best
  picture or Highest frame rate. It also reads what AMD Software is set to, globally and for Ember, warns about combinations
  that cost smoothness, says what to set instead, and looks again when you are done. It never changes AMD Software itself.
  Later, *Adaptive Tuning* can suggest a better picture size from how the game really ran, with one-click undo.
- **Performance numbers you can trust.** Only real play counts: menus, pauses, loading screens and a game left alone are
  left out. The 1% low comes from single frames, not from averages. *Performance Report* shows your last sessions and
  compares two of them. Where the cause isn't clear, it says so. Everything stays on your PC.
- **Settings and saves that don't get lost.** Ember has its own folder, saves its settings in one step so that a crash can't
  leave half a file, and copies from another emulator only when you ask. *Settings History* keeps a copy at every change and
  says what changed. *Earlier Saves* copies a game's saves when you start and close it, and puts one back when you ask.

How that compares with Fritchii 6.5 and Lichii, with sources: [COMPARISON.md](docs/ember/COMPARISON.md). The performance
overlay and the first form of the settings backups come from Fritchii.

| | Made for | Also expected to start |
| --- | --- | --- |
| System | Windows 11, 64-bit | Windows 10, 64-bit. Linux: [a preview](docs/ember/LINUX.md), not yet played on a real PC |
| Graphics | AMD Radeon RX 6000 or newer, AMD's own driver | NVIDIA and Intel cards: use the official Fritchii or Lichii there |
| Processor | AMD Ryzen 5000 or newer | Any with AVX2 (Ryzen, or Intel Core from 2013 on) |

Games, keys and firmware are not included, and we can't help you find them. Use only what you dumped from your own console.

## One project, three control paths

[Choose a setup](https://yehsukasthelomassus.github.io/ember/) · [Performance work](docs/ember/PATCHES.md)

| Where you play | Start here | Focus |
| --- | --- | --- |
| Ember on Windows | **Tools → Mouse and Keyboard** | Camera, aiming and a ready-made layout, built in |
| Fritchii or a supported Lichii build | [Mouse Camera](https://github.com/YehsukasThelomassus/oot-fritchii-mouse-camera) | Right-button aim, acceleration and sensitivity steps |
| Lichii with remappable prompts | [Keyboard & Mouse](https://github.com/YehsukasThelomassus/oot-lichii-keyboard-mouse) | Layout editor, button hints and optional experimental native movement |

**What’s integrated today.** Camera and keyboard are part of the emulator for Ocarina of Time 2.0.0. Choose **Tools → Mouse and Keyboard**. Input is opt-in. It includes a reversible layout, raw camera input, 14 speeds, optional acceleration and motion aiming. [Mouse tests](src/tests/yuzu/ember_mouse.cpp) and [input code](src/yuzu/fritchii/ember_mouse_input.cpp) live with the feature. Per-session performance reports and adaptive tuning are built in too. New work appears on [ember-next](https://github.com/YehsukasThelomassus/Ember-Emu/tree/ember-next) first. Check [published releases](../../releases) separately for availability.

Use one input provider at a time. Keep a clean copy of your settings. An external helper's release applies to the builds it lists. The links do not certify every combination or install patches. For a useful comparison, include the emulator revision, control mode and a short repeatable movement. Omit game files, keys, paths and identifiers.

Fritchii and Lichii supply the emulator lineage. The controls projects retain the original contributors and licence notices, including the work of joaobyss and exgde. Submit input-specific fixes to the matching repository so they remain useful independently.

## Install

1. Check [published releases](../../releases). If none are available, this is a source preview. Wait for a tested build or use the build instructions below.
2. [Verify the download](#checking-your-download) before running it. Stop if checks fail or Windows flags the file as unsafe.
3. Start Ember and follow the first-run steps. If you already use Fritchii, Lichii or Eden, choose
   **Help > Import from Another Emulator Folder...** to copy your settings and saves. The other folder is never changed.

## What is different from Fritchii 6.5

| Change | What was checked | What was not |
| --- | --- | --- |
| Reciprocal and square root estimates take a short path in the processor emulation | Same result and flags as the original for 18.4 billion inputs, among them every 32-bit value in 4 floating-point modes. One call: 8.6 → 2.7 ns and 7.2 → 3.5 ns (Ryzen 7 5700X3D, synthetic test) | The effect on a game's frame rate |
| One division instruction no longer reports false errors | Unit tests | A game that shows the difference |
| Long runs of register copies no longer slow down the recompiler | The recompiler's 145 tests | The effect in games |
| Fewer GPU barriers when games copy command lists | Code review; in use in Lichii since December 2, 2026 | Frame rate on AMD |
| The window filter's *Auto* choice can't flip every frame | Code review | Side-by-side pictures |
| Closing a game while its shaders are still being prepared no longer hangs | The hang happened here in Ocarina of Time; its cause was found in the program's own stack report and fixed with Lichii's changes | Every way a game can hang |
| A switched off monitor no longer ends the game (AMD's driver) | The driver's answer and the way around it, with a small test program on an RX 6950 XT | Other cards and drivers |
| A game that gets stuck while closing no longer freezes the window for good | Tested by its author on Fritchii 5.8.4. In the hang above, the window closed after 70 seconds | |
| Built for AVX2 processors, tuned for Zen 3, with link-time and profile-guided optimization | Every build reports how much of the profile fits | Large, open areas; see the [first results](docs/ember/RESULTS.md) |

**First comparison with Fritchii 6.5: 102.7 against 96.3 frames per second (+6.8 %), ahead in all four pairs.** This is
preliminary: one easy place in *Ocarina of Time*, on one PC that was not quiet, with a 95 % interval from 0 to +14 %. Whether
Ember stutters less is not settled. [Every pass, the method and the weak points](docs/ember/RESULTS.md). If you compare the two
yourself, please [tell us](../../issues/new/choose), whatever comes out.

**Fewer long frames when the camera turns.** Large images on their way back to the game's memory used to land all in one frame. Ember
spreads them out. The same build with this on and off, four passes each in the same place: the **0.1 % low rose from 52 to 67 frames
per second** (+28 %, 95 % interval +14 to +44 %), the 1 % low from 77.5 to 81.9, and stutters fell from 3.9 to 1.0 a minute. The
average stayed the same. [All passes](docs/ember/RESULTS.md#embers-own-changes-switched-on-and-off).

**One thing is worse for now:** Fritchii ships recipes that prepare many shaders ahead, from the first start. They belong to
Frizti and may not be used in other builds. Ember makes a list of its own on your PC, from your copy of the game and what you have
played, so expect more stutter in the first session. How close the list comes to Fritchii's is not measured yet. Preparing itself got
faster: [1.6 to 2.4 times as many shaders](docs/ember/RESULTS.md#preparing-shaders-windows-newer-memory-heap) are ready after the same time.

## Settings that matter on Radeon

The recommended settings are applied on first start, so most people need to change nothing.

- **OoT occlusion speed-up: Full** (Graphics > Advanced). Ember offers it on Radeon cards as "Faster mode for AMD": say
  yes. On a discrete card it also turns on the third graphics thread, which AMD's driver gets only at *Full*. It takes
  effect when the game starts.
- **Too slow, and the graphics card is at 95 % or more?** Lower *render height* first: FSR scales the picture back up
  to the output size, so it stays sharper than a lower output would.
- **Too slow, and the graphics card is not busy?** The processor is the limit, and a lower resolution won't help. Close
  other programs, or choose the 30 FPS mode for an even frame rate.
- **Mesh shaders: leave on Automatic.** On RX 6000 cards the native path can hang the graphics driver.
- **FreeSync:** turn it on in Windows and in AMD's software.

## Troubleshooting

| Problem | Try this |
| --- | --- |
| It doesn't start, or closes at once | Update AMD's driver. Check that your processor has AVX2 (every Ryzen does) |
| Stutter in a new area | Normal the first time. If the same spot stutters on every visit, report it |
| Window stays on "Closing software..." | Wait up to three minutes: Ember then ends by itself. Please send us the log |
| Settings seem wrong | Settings > General > **Reset to Defaults**. Your current ones are saved first |
| Remove Ember | Windows *Settings > Apps > Ember*. Saves and settings live in `%APPDATA%\ember-emu` |

A portable copy keeps everything in a folder named `user` beside `ember.exe`, if that folder exists. When you
[report a problem](../../issues/new/choose), attach the log (**Help > Export Log**) after checking it for anything private.
Please don't take Ember's problems to Fritchii's or Lichii's authors.

## Checking your download

Windows can warn about an unsigned build. Verify the source and artifact independently before opening it.

- **Compare the checksum.** In PowerShell, `Get-FileHash .\Ember-v1.0-Setup.exe` must show the value in the release's
  `SHA256SUMS.txt`.
- **Check where it was built.** `gh attestation verify .\Ember-v1.0-Setup.exe --repo YehsukasThelomassus/Ember-Emu`
  ([GitHub CLI](https://cli.github.com/)) proves that GitHub built this exact file from this repository's public code.
- **Or build it yourself**, as below.

Ember looks for updates only in this repository's releases, and checks each download against its published checksum.

## Build from source

The release is built by [`ember-windows.yml`](.github/workflows/ember-windows.yml), which is the exact recipe. To get the
same build from a fork, enable Actions there and run that workflow. For a quick local build without the profile you need
Visual Studio 2022 Build Tools, CMake 3.31, Ninja, Qt 6.8.3 (`msvc2022_64`, with Charts) and `glslangValidator`. In an "x64
Native Tools" prompt:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DYUZU_USE_BUNDLED_QT=OFF -DQt6_DIR=C:/Qt/6.8.3/msvc2022_64/lib/cmake/Qt6 -DENABLE_WERROR=OFF
cmake --build build --target yuzu
```

More: [build guide](docs/Build.md) · [contributing](CONTRIBUTING.md) · [following upstream](docs/ember/UPSTREAM.md) ·
[the profile](docs/ember/PROFILE.md)

## Credits and licence

Ember is almost entirely other people's work:

- **Frizti**, for [Fritchii](https://github.com/Frizti/Fritchii). *Shader precompile system by Frizti (Fritchii).*
- **zortos293** and contributors, for [Lichii](https://github.com/zortos293/Lichii), its fixes and the public profile.
- The **Eden** and **yuzu** projects and everyone who contributed to them.
- The authors of each change we took over, named in [PATCHES.md](docs/ember/PATCHES.md).
- *Dynamic FPS* by Dark.
- **exgde**, for the [mouse camera and keyboard play](https://github.com/exgde/oot-lichii-keyboard-mouse) that Ember's
  mouse support is [built on](https://github.com/YehsukasThelomassus/oot-fritchii-mouse-camera) ([MIT](LICENSES/MIT-MouseCamera.txt)),
  and the authors of [windows-pointer-linux](https://github.com/junaga/windows-pointer-linux) for the pointer acceleration
  ([BSD](LICENSES/BSD-3-Clause-WindowsPointer.txt)).

Ember is free software under the [GNU GPL, version 3 or later](LICENSE.txt), with
[Frizti's additional terms](LICENSES/Fritchii-Additional-Terms.txt) for the shader precompile system. It is not affiliated
with or endorsed by Nintendo, AMD, Fritchii, Lichii or Eden. Product names belong to their owners.
