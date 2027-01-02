# What Ember changes

Everything we looked at, taken or not, is in the [upstream registry](UPSTREAM_REGISTRY.md).

Base: Fritchii 6.5, commit [`61fa4fdda8`](https://github.com/Frizti/Fritchii/commit/61fa4fdda878f80337f538ead46ec6289e751a9c).
Each change is a commit of its own, so `git revert <commit>` takes out exactly that one. To list them:
`git log --oneline 61fa4fdda878f80337f538ead46ec6289e751a9c..HEAD`.

*Verified* means a test or measurement exists, and only for what it says. The only controlled frame-rate
measurement in a game is the whole of `1fdb2edf55` against 6.5 ([RESULTS.md](RESULTS.md)), not one of a single change. What came later
(second round below) has not been measured.

## Taken from others

| Change | Origin and author | Why | Evidence | Remove it when |
| --- | --- | --- | --- | --- |
| End the process instead of a stuck emulation thread | [Fritchii #57](https://github.com/Frizti/Fritchii/pull/57), Arizona-dev; 6.5 port by mattbrocklehurst | After 10 s without progress, 6.5 kills the thread and can freeze the window for good | The author's stall tests on 5.8.4. Seen at work here: a stuck close ended after 70 s. It contains a hang, it doesn't prevent one | The teardown can't hang, or the pull request is merged |
| Services stop without a deadlock, finish starting first, and return before what they use is freed | [Lichii #1417](https://github.com/zortos293/Lichii/pull/1417), Jay; [#3877](https://github.com/zortos293/Lichii/pull/3877), [#4030](https://github.com/zortos293/Lichii/pull/4030) and [#2250](https://github.com/zortos293/Lichii/pull/2250), zortos293 | Closing during the shader load hung for good | The hang was reproduced on 6.5's code and read from its thread stacks. Two tests start and stop a small program | as above |
| Only the window's layers decide the Auto filter | Part of [Fritchii #79](https://github.com/Frizti/Fritchii/pull/79), kakavasha729 | A hidden capture layer could flip the filter every frame | Code review | #79 is merged |
| One barrier pair per batch of command list copies | [Lichii #2797](https://github.com/zortos293/Lichii/pull/2797), zortos293 | Fewer GPU barriers | Code review of the merged result: the copies in a batch don't overlap | The base is a Lichii that has it |
| Identity chains don't grow with the block | [Lichii #4088](https://github.com/zortos293/Lichii/pull/4088), danieljesus | Less work in the recompiler on long blocks | Verified: 145 recompiler tests, with 6.5's shipped switches and without | as above |
| Reciprocal estimate, short path | [Lichii #3695](https://github.com/zortos293/Lichii/pull/3695), NNHeadPOV | Less host work per instruction | Verified, see below | as above |
| Reciprocal square root estimate, short path | [Lichii #3698](https://github.com/zortos293/Lichii/pull/3698), NNHeadPOV | as above | Verified, see below | as above |
| FDIV 2S raises no false exceptions | [Lichii #3693](https://github.com/zortos293/Lichii/pull/3693), NNHeadPOV | Correctness | Verified: unit test over 3 register layouts and 4 modes | as above |
| Check only new instructions of a conditional block | [Lichii #4089](https://github.com/zortos293/Lichii/pull/4089), danieljesus | Translation time of such a block no longer grows with the square of its length | Unit tests; the author compared old and new on 200,000 random blocks | as above |
| Skip trace address lookups when diagnostics are off | [Lichii #3655](https://github.com/zortos293/Lichii/pull/3655), NNHeadPOV | Less work per compute launch | Code review | as above |
| A held draw builds its own pipeline when no worker has started it | Part of [Fritchii #62](https://github.com/Frizti/Fritchii/pull/62), ServerOmega | Shorter waits when many pipelines are new at once | Code review. Off switch: `EDEN_NX2_CLAIM_HELD_BUILDS=0` | #62 is merged |
| A wait for idle keeps a clean render pass open, **off by default** | [Lichii 19fb883e5b](https://github.com/zortos293/Lichii/commit/19fb883e5b), Augusto Almeida | Fewer render pass breaks and full barriers | Code review; on by default in Lichii. Title sequence of *Ocarina of Time* at its 60 fps cap, four runs on an RX 6950 XT: 1% low 53.3 without, 54.1 with, under our 3% limit. `EDEN_NX2_DEFER_WFI=1` turns it on | An A/B test shows no gain |
| Vertex buffers kept between draws are marked as used | Vertex part of [Lichii #4152](https://github.com/zortos293/Lichii/pull/4152), st0vE | Correctness | Code review; no failing case seen. `EDEN_NX2_MARK_KEPT_VERTEX=0` turns it off | Fritchii has it |
| Clock reads without the second fence | Eglantine f9654baf39, kraibse, via [Lichii #4407](https://github.com/zortos293/Lichii/pull/4407); the recompiler half is Ember's | Less work per clock read | Synthetic: 56 → 36 ticks | as above |
| 64-bit vector results are reused by the next whole-register read | [Lichii #3696](https://github.com/zortos293/Lichii/pull/3696), NNHeadPOV | Less work in recompiled code | Synthetic: 30.4 → 23.3 ticks a pair, same result | as above |
| Fewer allocations in the shader translator | Part of [Lichii #4399](https://github.com/zortos293/Lichii/pull/4399), zortos293 | A little less work per new shader | Verified: identical SPIR-V for generated programs. Synthetic: 9% fewer allocations, a small time gain at best | as above |
| Shorter x64 code for adds, register writes and zero extensions | Part of [Lichii #4322](https://github.com/zortos293/Lichii/pull/4322), zortos293 | Less work in recompiled game code | Verified: 147 recompiler tests, and 400 random blocks end in the same state. Synthetic: 3–7% fewer ticks in four loops, none in a fifth. `FRITCHII_JIT_SHORT_INTEGER=0` turns it off | as above |
| Above 1x resolution, images the driver can't scale itself are scaled from the right image | [Lichii #4006](https://github.com/zortos293/Lichii/pull/4006), zortos293 and danieljesus | AMD's driver can't do it for depth with stencil, so what was drawn there got lost. 6.5 has the same fault | Its authors ran the test on an RX 6650 XT and an RTX 5080. Not run in a game here. Needs the next row | as above |
| An image gets a defined layout before the first draw into it, and the framebuffer for scaling has its image's size | [Lichii #3784](https://github.com/zortos293/Lichii/pull/3784), Daniel Jesús Martín Flores | Drawing into an undefined image breaks Vulkan's rules. 6.5 does it with new multisampled images, and above 1x with images the driver can't scale itself | Code review and Lichii's tests. Not confirmed on a Radeon yet | as above |
| A copy waits for the blit or resolve before it | [Lichii #2563](https://github.com/zortos293/Lichii/pull/2563) | Correctness | Code review; no failing case seen | as above |
| An image whose scaled copy gets no video memory stays at native size | [Lichii #3997](https://github.com/zortos293/Lichii/pull/3997), and the stencil part of [#4222](https://github.com/zortos293/Lichii/pull/4222) | The failed allocation ended the game | Code review; running out of memory was not tried | as above |
| A full disk can't replace the driver's pipeline cache with a cut one | Part of Eglantine c8fa293d78, PastaLaPate | Otherwise every pipeline is compiled again at the next start | A small test program shows the missed error | Fritchii has it |
| The game's state is bound again after the applet capture layer | [Eden #4861](https://git.eden-emu.dev/eden-emu/eden/pulls/4861), John | Correctness, only with the window hidden | Code review; no failing case seen | Fritchii has it |
| Even frame cadence for variable refresh displays, **off by default** | Part of [Fritchii #79](https://github.com/Frizti/Fritchii/pull/79), kakavasha729 | Smoother pacing, for a few ms of delay | Only its author's numbers. `FRITCHII_VRR_CADENCE=1` turns it on | Fritchii has it |
| Compile options for `src/` only; LLVM 21–23 catch block workaround | Lichii's CMake files and [#3864](https://github.com/zortos293/Lichii/pull/3864), zortos293 | ThinLTO and PGO, and a compiler bug that crashes exception handling | Lichii's release builds use both | The compiler is LLVM 24 or newer (workaround) |
| Mouse camera for Ocarina of Time 2.0.0, and the mouse and keyboard play around it, **off by default** | [oot-fritchii-mouse-camera](https://github.com/YehsukasThelomassus/oot-fritchii-mouse-camera), based on [exgde's](https://github.com/exgde/oot-lichii-keyboard-mouse), MIT | Play with mouse and keyboard without a second program | See below. Not played in this form yet | The base has its own |
| About 50 fixes and speedups of the second round | Lichii, Eglantine; the table in the [registry](UPSTREAM_REGISTRY.md#second-round-january-1-2027) | Crashes, wrong results, stutter | Code review and unit tests, nothing played yet | as above |
| State writes kept for a method that never comes have a limit | [Lichii #4500](https://github.com/zortos293/Lichii/pull/4500), zortos293 | Memory that grew without end in some games | Unit test | The base is a Lichii that has it |
| A refused acquire, present or new swapchain only costs the picture | The idea and the list of answers: [Lichii #4477](https://github.com/zortos293/Lichii/pull/4477), zortos293 | A monitor that is switched, unplugged or off must not end the game | Unit test of the decisions. Not tried with a real monitor yet | as above |
| A submit refused for memory is tried once more | [Lichii #4479](https://github.com/zortos293/Lichii/pull/4479), zortos293 | Work that is done gives the driver memory back | Code review, nobody has seen it happen in Ember | as above |
| Windows' segment heap, through the program's manifest | The idea: [Lichii #1242](https://github.com/zortos293/Lichii/pull/1242), lalitshankarch | AMD's shader compiler waited for the lock of the old heap | [Measured](RESULTS.md): 1.6 to 2.4 times as many shaders ready after the same time, no difference in play. 20 starts without a fault | Windows makes it the default |
| Image transitions are ordered against what follows them | [Lichii #3783](https://github.com/zortos293/Lichii/pull/3783), danieljesus | After a copy, nothing made the next draw wait for the source image | Code review and the unit tests. Nobody has seen a wrong picture from it | The base is a Lichii that has it |
| Word lists, 32-bit privileged instructions, suspended delivery tasks | Lichii [#4475](https://github.com/zortos293/Lichii/pull/4475), [#4476](https://github.com/zortos293/Lichii/pull/4476), [#4501](https://github.com/zortos293/Lichii/pull/4501), zortos293 | Other games and the HOME Menu | Lichii's unit tests | as above |
| Windows PGO profile | [Lichii](PROFILE.md), zortos293 | Optimizes the code both projects share | The match is printed by every build | A profile trained on Ember replaces it |

**The two estimates:** old and new functions were compared in one program on result *and* status flags: every 16-bit input
in 7 floating-point modes, every 32-bit input in 4 modes and 67 million in each of 3 more, and 138 million 64-bit inputs
per mode. That is 18,350,538,752 inputs for each function, with 0 differences. Synthetic time per call on a Ryzen 7 5700X3D,
three runs: 8.6–8.7 → 2.7 ns and 7.2–7.3 → 3.5 ns. Games call them rarely or often, so this says nothing about frame rate.

**Mouse and keyboard play** (Tools > Mouse and Keyboard): the patch's 728 bytes are the published ones. The helper's
decisions (aiming, speed keys, conversation keys, Esc) are ported, and old and new were run side by side on 24 million scripted
steps with the same result. Changed on purpose: raw mouse counts instead of a changed Windows pointer speed, Windows'
acceleration computed in Ember ([windows-pointer-linux](https://github.com/junaga/windows-pointer-linux), BSD-3-Clause), no
injected keys, and an unused "quit" answer no longer counts for a later one. If a mod or an enabled cheat uses the same place
in the game, the patch stays out and Ember says why. `FRITCHII_EMBER_MOUSE=0` turns all of it off.

## Ember's own

- Name, icon, data folder (`%APPDATA%\ember-emu`), import and updates from this repository. Fritchii's licence terms don't
  allow its name on other builds.
- The build: `x86-64-v3` (AVX2) tuned for Zen 3, clang-cl 22.1.8, ThinLTO. A `generic` build for older processors can be
  started by hand.
- A shader worker that a draw is waiting for runs at normal priority until it is done (idea from Fritchii #62). Synthetic, with every
  logical processor busy: 2.5 s → 58 ms; no gain otherwise. `FRITCHII_HELD_BUILD_BOOST=0` turns it off.
- The shader translator keeps the values of its control flow pass per block. 6.5 has this, switched off; Lichii always does it.
  Verified: identical SPIR-V for generated programs. Synthetic: 12–18% less translation time. `EDEN_NX2_SSA_BLOCK_VALUES=0`
  turns it off.
- On AMD too, a depth pre-pass draw whose shader isn't ready is skipped, not waited for: an object can appear a little later.
  Code review only. `FRITCHII_ASYNC_REDRAWN_DEPTH=0` turns it off.
- Auto Setup and Adaptive Tuning. The decisions have unit tests; the tuning thresholds are chosen, not measured.
  `FRITCHII_EMBER_SETUP=0` and `FRITCHII_EMBER_TUNING=0` turn them off.
- Performance Report and the overlay's 1% low of real play. They read what Adaptive Tuning measures
  (`src/yuzu/fritchii/ember_play.h`), the causes counted for 6.5's Hitch lines, and the overlay's thread times. New: one
  counter for draws that wait for a shader, and a second reader of the thread times. The logic has unit tests, the numbers
  have not been checked in the game yet. `FRITCHII_EMBER_REPORT=0` turns the report off, View > 1% Low is off by default.
- Settings History: 6.5's settings backups (`config/backups`) with a copy at every change, 100 kept instead of 10, names,
  what changed, and a restore that stops when the current settings can't be saved first. The logic has unit tests.
  `FRITCHII_EMBER_HISTORY=0` turns the automatic copies off.
- Earlier Saves (`ember_saves.*`): a game's saves are copied when it starts and when it ends, if they changed, and can be put
  back. `FRITCHII_EMBER_SAVE_COPIES=0` turns the copies off. When a game ended by itself twice in a row, the next start asks
  what to do. The Saves window now uses the save folder from the settings; 6.5 always took the NAND folder's. Tested with
  made-up files only.
- Settings files are replaced in one step, so a crash can't leave half a file.
- A clear message on a processor without AVX2.
- While AMD's driver can't describe the window's surface (no monitor on), Ember presents at the window's size and asks again
  once a second. Before, that error ended the game. Checked with a test program, RX 6950 XT: 60 of 60 frames presented.
- One question or note a start at most, in place of up to four in a row.
- Second round, all from one long session log of 6.5 on the PC described in RESULTS.md, none measured in the game yet. Each has a switch in
  [switches.md](../fritchii/switches.md):
  - Cards with 14 GiB or more in a PC with 32 GB keep 2.5 GiB more of textures, and a page file that Windows manages counts as
    room. One 6144x6144 texture was deleted and made again many times, 21 to 27 ms each (`FRITCHII_EMBER_ROOMY_CACHE`).
  - A compute program that isn't ready runs as an unoptimized build until the real one is done. Two of them had stopped the
    game for 3.0 and 3.8 s (`FRITCHII_COMPUTE_FAST_FIRST`, in 6.5 but off). Synthetic, RX 6950 XT: the unoptimized build of a
    very large program takes 1.3 s instead of 2.2 s, that of a smaller one is hardly faster. So this shortens such a stop, it
    doesn't remove it; the shader list below is meant to.
  - A new render target isn't uploaded when a clear only has it bound (`FRITCHII_EMBER_PENDING_TARGETS`).
  - Ocarina of Time keeps the temporal upscaler in views where the game leaves its depth reader out (`FRITCHII_EMBER_KEEP_DEPTH`).
  - No search for zero pages while it finds little and RAM is plentiful: 16 passes had read 5 to 7 GB each for 3 to 49 MiB
    (`FRITCHII_EMBER_TRIM_IF_SHORT`).
  - Guest memory is touched on several threads before a large upload, and occlusion counts may span four banks.

- The packet ring of the second graphics thread (`one_follower.cpp`) has room for the header of a small pad. The header was written whole even
  when 8 bytes were left: up to 72 bytes behind the end of the buffer. The code is Fritchii's, and 6.5 has the same lines. With Windows' old heap
  nothing was seen from it; with the segment heap the game crashed on some starts. After the fix: 20 starts, no fault.
- Ember's own shader list (`src/video_core/nx2_predict.h`), in place of Fritchii's recipes. It is the method of Lichii's
  `tools/nx2-precompile` ([#895](https://github.com/zortos293/Lichii/pull/895), zortos293) inside the emulator, without Python: every
  shader program in the player's copy of the game is translated against guessed facts, the game's own tables say which are drawn
  together, and the pipelines recorded in play say with which render states. A wrong guess costs preparation time, never
  the picture: a draw checks a prepared pipeline against its real facts before it uses it.
  - What the measurements added: AMD's driver builds a second pipeline with a known pixel program in 1 to 3 ms instead of 85 to 680 ms,
    but only in the same session, and after a restart only the exact pipeline is fast (RX 6950 XT, driver 26.12.1, synthetic shaders). So
    exact pipelines are prepared, each pixel program's together, those of the shader archives already met first.
  - It is made at a start with 300 recorded pipelines or more, and again once there are twice as many. Nothing leaves the PC.
  - Verified: the state model and the compute states give the original scripts' results, byte for byte, on generated data; a list
    for an invented game reads back. Not run on the real game yet. `FRITCHII_EMBER_PREDICT=0` turns it off.
  - `.nx2recipe` files are not read, and a list that was made from one is left alone.
- Auto Setup sorts Radeon cards by names that include laptops (M, S), workstations and Ryzen AI Max. In 6.5's list, used by the Max
  Resolution question, the RX 6600M counted as a fast card because of the letter.

- AMD's driver and the name "yuzu Emulator". A Vulkan program tells the driver its name and its engine's. When both are
  "yuzu Emulator", AMD's Windows driver (26.12.1, RX 6950 XT) offers two depth formats it offers to no other name: `D24_UNORM_S8_UINT` and
  `X8_D24_UNORM_PACK32`. Nothing else Vulkan reports changes: 918 values compared, and the name of the .exe plays no part. Images in
  these formats hold floats, and copies to and from buffers carry those floats where the specification wants 24-bit numbers.
  - 6.5 and Lichii use that name, and so does Ember: it stays, because its other effects inside the driver are unknown. So Ember
    treats such an image as what it is, and converts on the GPU in both directions. All 2^24 values come back unchanged.
  - `FRITCHII_VK_APP_NAME` starts Ember under another name, to measure what the profile does. Measured, four pairs: no clear
    difference in anything. The first start under the new name took twice as long, so the name stays.
- Auto Setup reads AMD Software's settings, global and for Ember, through AMD's own interfaces (ADLX and the driver's library). It uses
  them for its choice, says which ones cost frame rate or smoothness and what to set instead, and looks again after the change.
  Ember never changes a setting of AMD Software, and nothing it reads leaves the PC.
- Mouse and keyboard play on Linux (`ember_mouse_desktop_x11.cpp`): the same play loop over X11, for X11 desktops, XWayland and Steam's
  gaming mode. `ember_mouse_x11_tests` passes against a real X server with simulated input. Not yet played.
- List draws on Radeon (`vk_mesh_list_pass.h`). Ocarina of Time culls its objects on the graphics card and writes each one's size into a
  command list. Fritchii feeds that number straight into the draw, but only with native mesh shaders, which are off on Radeon because
  they hang the driver. So there the emulator waited for the card to read the number back, for every such draw. Now a small program on
  the card passes it on. Tested on the RX 6950 XT with made-up counts. `FRITCHII_LIST_DRAW_EMULATED=0` turns it off.
  Measured on and off in the same build, four pairs of 45 seconds: 113.6 against 111.0 frames per second (95 % interval of the
  difference: -0.2 to +4.6 %, so not settled). The typical slowest frame of a second was 10.8 against 11.5 ms (off is 0.5 to 12.3 %
  longer). Stutters did not differ. The card was about 90 % busy in both, so this place leaves the processor side little to win.
- 2D copies to memory that isn't mapped (`unmapped_writer.h`). Ocarina of Time sends about one a frame in the place we test in. It can't
  change anything, but its target has no address, so the emulator took it for a write to anywhere. From then on, each read of data
  the card had written waited for everything before it. Such a copy is now known by its unmapped target, as long as the memory map stays
  the same. `FRITCHII_UNMAPPED_BLITS=0` turns it off.
  Measured the same way: no clear difference in frame rate, lows or stutters. Processor time per frame was 71.2 ms with it and 72.2 ms
  without (0.0 to 2.8 %).

- Mesh draws on Radeon run together (`vk_pass_prelude.h`). There, a mesh draw's programs run as compute work, which can't happen inside
  a render pass. So each of about 44 such draws a frame ended the pass, ran up to four steps with a wait after each, and began the
  pass again. Now the steps of all draws of a pass run in front of it, with one wait per step. In the place we test in, 79 % of the
  draws can. A draw that reads what the pass has drawn, or writes buffers, stays where it was. Lichii
  [#2492](https://github.com/zortos293/Lichii/pull/2492) by danieljesus had the idea of moving this work first, for Apple's graphics;
  the rule about writes is from there. `FRITCHII_MESH_BATCH=0` turns it off.
  Measured on and off in the same build, four pairs of 45 seconds without a frame limit: 117.7 against 114.7 frames per second
  (95 % interval of the difference: +2.0 to +3.4 %), 2.1 % less processor time per frame (0.1 to 4.1 %). The card had about 7 % less
  to do (736 to 683 ms per second, one run each). Lows and stutters: no clear difference. Neighbouring frames differ a little more,
  1.2 against 1.1 ms. Brightness, colours, detail and sudden jumps of the picture were the same, by numbers.
- Linux (`.github/workflows/ember-linux.yml`, `tools/ember/package-linux.sh`): an AppImage and a `.tar.gz`, built and tested by GitHub.
  Asked to end (SIGTERM), Ember closes without a question. The update check opens the release page there. [What was tested](LINUX.md).
- Joy-Con driver: two places that read memory in a way C++ doesn't define, a copy of nothing from a null pointer and motion samples
  read through a misaligned pointer. Found by the checks of the Linux build. Neither did harm on a PC's processor.
- Waiting for the graphics card with the processor's own sleep instruction (`FRITCHII_HWWAIT_GPU`). Measured, six pairs: no clear
  difference in anything. It stays off.
- Joy-Con 2 through JoyCon2Link can be turned on, joined and split in the Controls window. The driver and the window parts are
  Lichii's (zcozns-maker). Off unless the player turns it on. Tested with a simulated radio only.
- `FRITCHII_UPSCALE_WAVE=32` or `64` asks the card to run the upscaler's compute shaders in groups of that size. Measured with 64,
  four pairs: no clear difference in anything. The driver chooses, as before.
- Large images that the texture cache writes back to the game's memory no longer all land in one frame: at most 4 MiB a frame, or one
  image, as long as the card has memory to spare. In Ocarina of Time a camera turn queued several of about 7 MiB at once, and that
  frame took 20 to 30 ms. `FRITCHII_LAND_PACE=0` turns it off. Measured on and off in the same build, four pairs of 45 seconds
  without a frame limit: 0.1 % low 67.2 against 52.4 frames per second (95 % interval of the gain: +14 to +44 %), 1 % low 81.9
  against 77.5 (+1 to +10 %), 1.0 against 3.9 stutters a minute. Average frame rate: no clear difference.
- Depth images with stencil and several levels on AMD's Windows driver, two faults found with Lichii
  [#4218](https://github.com/zortos293/Lichii/pull/4218) and plain Vulkan calls on an RX 6950 XT (driver 26.12.1). The largest level
  of a small new image lost its depth when it was uploaded, and copies between such images wrote wrong stencil values. The barrier
  before the first upload now says "memory write", and the copies go through a buffer. New tests for both. Not seen in a game.
- `FRITCHII_PADDED_TARGETS`: a render target that the game rounds up to whole memory blocks is one image instead of two with copies
  between them (Lichii #2470 and #4499, zortos293 and DuskDarf1). 1, the default, is for Donkey Kong Bananza. 2 adds Ocarina of Time
  and is not measured yet.
- After the first session, Ember says once that it has recorded enough to make its shader list, and offers to start the game again
  (`src/yuzu/fritchii/ember_prepare.cpp`). Not seen with the real game yet.

## Credit that must stay

*Shader precompile system by Frizti (Fritchii).* Its files (`nx2_precompile.cpp`, `nx2_precompile.h`,
`precompile_gate.h`) are under [additional terms](../../LICENSES/Fritchii-Additional-Terms.txt): keep the credit, and mark
changed versions as changed. Frizti's `*.nx2recipe` files are all rights reserved. They must never be added to this
repository, a package or an import. The build stops if it finds one.

## Looked at and left out

The most important ones. The [registry](UPSTREAM_REGISTRY.md) has all of them, with exact commits.

| Change | Reason |
| --- | --- |
| Lichii [#3677](https://github.com/zortos293/Lichii/pull/3677), [#3683](https://github.com/zortos293/Lichii/pull/3683) (recompiler) | Build on Lichii options that 6.5 doesn't have |
| Lichii [#4407](https://github.com/zortos293/Lichii/pull/4407) (faster render thread) | Merged on December 31, 2026 as `d3705ab600`. Measured on NVIDIA, and most of it needs Lichii's own render thread. Only its clock reads are in Ember |
| Lichii [#3405](https://github.com/zortos293/Lichii/pull/3405) (render thread on AMD's Windows driver) | Open, and 6.5 has a third GPU thread of its own there |
| Fritchii [#75](https://github.com/Frizti/Fritchii/pull/75) (Direct NVN) | A second renderer of 39,000 lines, with open issues |
| Fritchii [#62](https://github.com/Frizti/Fritchii/pull/62) (fewer shader hitches), the rest of it | Written for an older version, doesn't apply to 6.5 as a whole |

A new entry needs its origin, author, reason, evidence and the condition for removing it.
