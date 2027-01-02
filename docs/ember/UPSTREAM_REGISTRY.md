# Upstream registry

Every outside change we looked at, and what we decided. Each change has one row, also when several forks carry it.
What Ember contains, and why, is in [PATCHES.md](PATCHES.md). How to take a change is in [UPSTREAM.md](UPSTREAM.md).

Last look: January 2, 2027, in the morning. Lichii `nx2` from the common base `27226d2568` (November 5, 2026) up to `58d007d902`, Eglantine
`nx2` up to `0ec41f2503`, Eden `master` from November 21, 2026.

**Status**

- *adopted*: taken as it was
- *adapted*: taken in part, or rewritten for 6.5
- *present*: 6.5 or Ember already does this, maybe in another form
- *later*: could help, but something is missing (see the last column)
- *left out*: no

**Licence:** everything here is GPL-3.0-or-later, like Ember. All authors are named as in the commit.

**Evidence** means ours. *Synthetic* is a small test program on a Ryzen 7 5700X3D, never a game. *Review* means we read
the code. Numbers marked *theirs* come from the author. Under 3% counts as no result.

## Adopted or adapted

| Change | Commit | Author | Status | Needs | Hardware | Risk | Our evidence | Look again when |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| [Lichii #4399](https://github.com/zortos293/Lichii/pull/4399): fewer allocations in the shader translator | `9b068d4f43` | Zortos | adapted: SSA pass and block lists. The other two parts change code 6.5 doesn't have | nothing | all | low | Identical SPIR-V for three sets of generated programs. Synthetic: 9% fewer allocations, 2–6% less time in two of three program sets, so a small gain at best | the base has it |
| [Lichii #4322](https://github.com/zortos293/Lichii/pull/4322): shorter recompiled code | `25f1beb3c9` | Zortos | adapted: integer adds, W writes, zero extensions | nothing | x64 | low | 147 recompiler cases, 400 random blocks with the same result. Synthetic: 3–7% fewer ticks, 0% in one loop | the base has it |
| Eglantine: keep the old pipeline cache when a save fails | `c8fa293d78` | PastaLaPate | adapted: 6.5 missed only the full disk case | nothing | all | low | A small program shows the missed error | the base has it |
| [Eden #4861](https://git.eden-emu.dev/eden-emu/eden/pulls/4861): state after the applet capture layer | `e63e77253c` | John | adopted | nothing | all | low | Review. Nobody has seen the fault | the base has it |
| [Lichii #4089](https://github.com/zortos293/Lichii/pull/4089): conditional block check | `1a04e7943a` | Daniel Jesús Martín Flores | adopted | nothing | all | low | Unit tests | the base has it |
| [Lichii #4088](https://github.com/zortos293/Lichii/pull/4088): identity chains | `77a108e28a` | Daniel Jesús Martín Flores | adopted | nothing | all | low | Unit tests | as above |
| [Lichii #3695](https://github.com/zortos293/Lichii/pull/3695): reciprocal estimate | `49c6909d7c` | Head (NNHeadPOV) | adopted | nothing | all | low | 18 billion inputs, no difference | as above |
| [Lichii #3698](https://github.com/zortos293/Lichii/pull/3698): reciprocal square root estimate | `eacd61c71d` | Head (NNHeadPOV) | adopted | nothing | all | low | 18 billion inputs, no difference | as above |
| [Lichii #3693](https://github.com/zortos293/Lichii/pull/3693): FDIV 2S exceptions | `d6800558ae` | Head (NNHeadPOV) | adopted | nothing | all | low | Unit test | as above |
| [Lichii #3696](https://github.com/zortos293/Lichii/pull/3696): D writes reused by Q reads | `4866501cdc` | Head (NNHeadPOV) | adopted | nothing | all | low | Unit test. Synthetic: 30.4 → 23.3 ticks a pair | as above |
| [Lichii #3655](https://github.com/zortos293/Lichii/pull/3655): trace lookups only with diagnostics on | `a92bfa6881` | Head (NNHeadPOV) | adopted | nothing | all | low | Review | as above |
| [Lichii #2797](https://github.com/zortos293/Lichii/pull/2797): one barrier pair per copy batch | `e981517dfc` | Zortos | adopted | nothing | all | low | Review | as above |
| [Lichii #3864](https://github.com/zortos293/Lichii/pull/3864): empty catch blocks | `2a5b526c80` | Zortos | adopted | LLVM 21–23 | Windows | low | Review | the compiler is LLVM 24 |
| Lichii: wait for idle keeps a clean pass open | `19fb883e5b` | Augusto Almeida | adapted | nothing | all, mostly AMD | medium: rendering order | Review | something flickers, or an A/B test in the game |
| [Lichii #4152](https://github.com/zortos293/Lichii/pull/4152): kept vertex buffers marked as used | `dff3c3f2ab` | st0vE | adapted: vertex part | nothing | all | low | Review | the base has it |
| Eglantine: clock reads without the second fence (also in [Lichii #4407](https://github.com/zortos293/Lichii/pull/4407)) | `f9654baf39` | kraibse | adapted, recompiler half added | nothing | x64 | low | Synthetic: 56 → 36 ticks | as above |
| [Fritchii #57](https://github.com/Frizti/Fritchii/pull/57): end a stuck process | `d31ba4d968` in Ember | Arizona-dev; 6.5 port by mattbrocklehurst | adapted | nothing | all | low | Review | the cause of the hang is known |
| [Fritchii #79](https://github.com/Frizti/Fritchii/pull/79): Auto filter, even frame cadence | `845fa62131`, `584d58430a` | kakavasha729, commits by Claude | adapted: cadence is off by default | variable refresh display | AMD | none while off | Review | a cadence test on a VRR display |
| [Fritchii #62](https://github.com/Frizti/Fritchii/pull/62): fewer shader hitches | `d2985bf10` | ServerOmega | adapted: a held draw builds its own pipeline. The capped wait can lose draws for good | nothing | all | low | Synthetic: 102.9 → 9.8 ms behind 30 builds | #62 is rebased on 6.5 |
| [Lichii #4006](https://github.com/zortos293/Lichii/pull/4006): scale images with a draw from the other image | `94ce7a0a2e` | Zortos, danieljesus | adopted, with its test | nothing | AMD above 1x resolution; multisampled images on every card | low | Review: 6.5 reads and writes the same image there. *Theirs*: test run on an RX 6650 XT and an RTX 5080 | the base has it |
| [Lichii #3784](https://github.com/zortos293/Lichii/pull/3784): layouts and framebuffer sizes when scaling with a draw | `9b2e4a940c` | Daniel Jesús Martín Flores | adapted, with its tests: no zeros for a stencil-only image | nothing. #4006 needs it | as #4006, and new multisampled images at any resolution | low | Review: 6.5 draws into images with no layout | the base has it |
| [Lichii #2563](https://github.com/zortos293/Lichii/pull/2563): transfer stage after blit and resolve | `830e773c3d` | see the commit | adopted | nothing | all | low | Review | the base has it |
| [Lichii #3997](https://github.com/zortos293/Lichii/pull/3997): native size when the scaled copy gets no memory | `27a55e11ee` | see the commit | adapted, with the stencil part of [#4222](https://github.com/zortos293/Lichii/pull/4222) (`9727a531ea`) | nothing | all, above 1x | low: acts only after a failed allocation | Review | the base has it |
| [Lichii #3983](https://github.com/zortos293/Lichii/pull/3983), [#3946](https://github.com/zortos293/Lichii/pull/3946), [#3119](https://github.com/zortos293/Lichii/pull/3119): depth with stencil copied in the guest's layout | `c3375cb189`, `d75d845ee8` | see the commits | adapted, and carried on: uploads too, and 24-bit depth exact in both directions (see *AMD's driver and the name "yuzu Emulator"* in [PATCHES.md](PATCHES.md)) | nothing | AMD; games that read depth back or write it from the CPU | low | 404 checks in 21 Vulkan tests on an RX 6950 XT, driver 26.12.1. All 2^24 depth values come back unchanged | the base has it |

### Second round, January 1, 2027

Code review and unit tests only. **No change in this table has been measured or played in a game yet.** The ones marked *own form* were
written again for 6.5's structures. The author of each is in its commit (`git log 1fdb2edf55..`).

| Area | Changes | What for |
| --- | --- | --- |
| Shader preparation | [#895](https://github.com/zortos293/Lichii/pull/895) (`tools/nx2-precompile`, own form in C++) | A list of pipelines to prepare, made on the player's PC without Fritchii's recipes |
| Textures | Lichii #1797 `dc12b0954a` (own form), [#296](https://github.com/zortos293/Lichii/pull/296), [#1898](https://github.com/zortos293/Lichii/pull/1898), #2518 (upload part) | Large ASTC textures reuse their decode images and decode at most 128 MiB at a time; shaders wait for uploads, copies and clears |
| Buffers and page protection | [#1436](https://github.com/zortos293/Lichii/pull/1436), [#700](https://github.com/zortos293/Lichii/pull/700), [#2652](https://github.com/zortos293/Lichii/pull/2652), [#2007](https://github.com/zortos293/Lichii/pull/2007), #264 | Fewer page protection calls; uploads don't end a render pass when their region is free |
| GPU threads | [#4118](https://github.com/zortos293/Lichii/pull/4118), [#2237](https://github.com/zortos293/Lichii/pull/2237) (own form) | The waiting thread sleeps, and is woken once instead of at every packet |
| Races and lifetimes | [#4203](https://github.com/zortos293/Lichii/pull/4203) (own form), [#2909](https://github.com/zortos293/Lichii/pull/2909), [#2746](https://github.com/zortos293/Lichii/pull/2746), [#4114](https://github.com/zortos293/Lichii/pull/4114) and the query bank, fence thread and syncpoint fixes by danieljesus | Rare crashes and hangs |
| Occlusion and skipped draws | #718 (own form), draws that exist for their data | Less flicker of water and windows; no lost data from a skipped draw |
| Recompiler | [#4156](https://github.com/zortos293/Lichii/pull/4156), [#4039](https://github.com/zortos293/Lichii/pull/4039), [#4130](https://github.com/zortos293/Lichii/pull/4130), [#4031](https://github.com/zortos293/Lichii/pull/4031), [#4270](https://github.com/zortos293/Lichii/pull/4270), [#4439](https://github.com/zortos293/Lichii/pull/4439), [#4440](https://github.com/zortos293/Lichii/pull/4440), [#3676](https://github.com/zortos293/Lichii/pull/3676), and two in our own form: short state addresses, inline rounding and estimates | Four wrong results fixed, shorter code |
| CPU writes | [#4435](https://github.com/zortos293/Lichii/pull/4435) (part) | No lost write past a 2 KiB page; eight open pages per core |
| Memory | [#1820](https://github.com/zortos293/Lichii/pull/1820), [#1858](https://github.com/zortos293/Lichii/pull/1858), [#4337](https://github.com/zortos293/Lichii/pull/4337) (own form) | Cheaper lookups of mapped ranges |
| Ocarina of Time | [#3899](https://github.com/zortos293/Lichii/pull/3899) | No black flash when the item menu closes above 60 fps |
| Upscaler | [#1624](https://github.com/zortos293/Lichii/pull/1624), [#4333](https://github.com/zortos293/Lichii/pull/4333), FSR resources kept across resolution changes | FSR 3.1.6; no stall when the picture size changes |
| Audio | [#850](https://github.com/zortos293/Lichii/pull/850), [#3085](https://github.com/zortos293/Lichii/pull/3085), [#3087](https://github.com/zortos293/Lichii/pull/3087), [#3099](https://github.com/zortos293/Lichii/pull/3099), GoatTech-42's four bounds fixes; Eglantine `01384ff759` (the idea) | No writes out of bounds; the sound queue fills again after it ran dry |
| Controllers | SDL 3.4.20 with libusb; Lichii's controller fixes since the common base in one commit (`18e48c3e03`) | Switch 2 controllers over USB, two Joy-Con pairs told apart, a controller that reconnects keeps its player. Unit tests; only tried with simulated controllers |
| Services | Old display service idles, timer thread not woken by its own events ([#3656](https://github.com/zortos293/Lichii/pull/3656)), [#4345](https://github.com/zortos293/Lichii/pull/4345) | Less work in the background |
| Checks of game data | [#3048](https://github.com/zortos293/Lichii/pull/3048), [#3108](https://github.com/zortos293/Lichii/pull/3108), 1D copy length, instanced vertex arrays | Correctness |

Read in this round and left out:

| Change | Reason |
| --- | --- |
| Lichii [#4470](https://github.com/zortos293/Lichii/pull/4470) (uploads that overtake a command), [#4427](https://github.com/zortos293/Lichii/pull/4427) (constant buffers), [#4471](https://github.com/zortos293/Lichii/pull/4471) (cancelled write-backs), all open | Ember doesn't have these faults: 6.5 marks every such use, compares constant buffer pages with a copy, and has no write-backs of this kind |
| Lichii [#4406](https://github.com/zortos293/Lichii/pull/4406) (less work for each draw), open | For Lichii's own NVN draw path, which 6.5 doesn't have |
| Direct NVN and the vertex path of Lichii and Eglantine | [#4129](https://github.com/zortos293/Lichii/pull/4129) was slower in Ocarina of Time (theirs), Eglantine has an open crash in AMD's driver (#1025), and neither runs FSR there |
| `9b068d4f43` (rest), `76bf4baf9a`, `d470f2e12c`, Eglantine's vertex and mesh rounding and shared memory order | They change the shader translator, so every player would have to prepare all shaders again. Worth it for a fault someone sees |
| Fused ASTC to BC shaders `972acd48a1` | Only its barrier fix is taken. 6.5's two passes work on AMD, and Eglantine turned the fused one off there |
| `05241449f8` | Gives a wrong result in a known case |
| `a529720bc3` (waiting threads sleep earlier) | Could cost frames as well as save them: needs a measurement |
| `42bb2ed8c7` | Saves an allocation that Windows' library doesn't make |
| [#2659](https://github.com/zortos293/Lichii/pull/2659) (Z24 as D32) | Changes depth values, and nobody reported a fault |
| Another memory allocator | Mixed with Qt's libraries, it can crash. Windows' own segment heap is used since January 2, 2027: [#1242](https://github.com/zortos293/Lichii/pull/1242) above, with the [measurements](RESULTS.md) |

### Third round, January 2, 2027

Lichii's fourteen changes since the evening before. Code review and unit tests only, none of it played in a game yet.

| Change | Commit | Author | Status | What for |
| --- | --- | --- | --- | --- |
| Lichii [#4500](https://github.com/zortos293/Lichii/pull/4500): state writes without an end | `58d007d902` | zortos293 | adapted: same limit, other places | A game that never runs the method they wait for used more and more memory |
| Lichii [#4479](https://github.com/zortos293/Lichii/pull/4479): a submit refused for memory | `14eb812212` | zortos293 | adapted: the second try. Ember has its own way to end | One more try once the card is idle, before the game ends |
| Lichii [#4477](https://github.com/zortos293/Lichii/pull/4477): a surface the driver can't describe | `19f27c514b` | zortos293 | adapted: Ember already went on without a monitor, it now does so after a refused acquire, present or new swapchain, too | Monitor switched off, unplugged or changed while playing |
| Lichii [#4476](https://github.com/zortos293/Lichii/pull/4476): privileged 32-bit instructions | `49e3665a85` | zortos293 | adopted | A 32-bit game could end the emulator |
| Lichii [#4475](https://github.com/zortos293/Lichii/pull/4475): empty word list archive | `0dfce3dc1e` | zortos293 | adopted | Games that open a numbered list find it |
| Lichii [#4501](https://github.com/zortos293/Lichii/pull/4501): suspended delivery task | `d60822079d` | zortos293 | adopted | Games that ask for it get an object |
| Lichii [#4495](https://github.com/zortos293/Lichii/pull/4495), [#2632](https://github.com/zortos293/Lichii/pull/2632): texture buffer views pile up | `a9a52afaa9`, `0f869c5d57` | zortos293 | later | The fault is here too: about a million views after hours in one game (theirs). Ember keeps finished draws in more places than Lichii, and a view dropped under one of them would crash. Look again when a game's memory grows |
| Lichii [#4496](https://github.com/zortos293/Lichii/pull/4496): pipeline replaced during its lookup | `7cd7b47dae` | zortos293 | left out | Ember's lookup never replaces a pipeline |
| Lichii [#4502](https://github.com/zortos293/Lichii/pull/4502): event filter of the launcher | `0b468446be` | zortos293 | left out | Lichii's own launcher |
| Lichii [#4483](https://github.com/zortos293/Lichii/pull/4483), [#4485](https://github.com/zortos293/Lichii/pull/4485), [#4493](https://github.com/zortos293/Lichii/pull/4493), [#4494](https://github.com/zortos293/Lichii/pull/4494), [#4474](https://github.com/zortos293/Lichii/pull/4474) | – | zortos293 | left out | Add-on logs, rooms and a test for parts Ember doesn't have or nobody reported a fault in |

Open requests read the same morning (not merged in Lichii yet):

| Request | Author | Status | Why |
| --- | --- | --- | --- |
| [#4470](https://github.com/zortos293/Lichii/pull/4470): an upload overtakes a recorded command that reads the same bytes | danieljesus | one line taken | Ember already marks the bytes of list draws, conditions, reports and DMA copies. New: the source of a DMA copy is marked again once its image is ready |
| [#4427](https://github.com/zortos293/Lichii/pull/4427): old constant buffer data stays bound | st0ve-b0t | not needed | Ember compares write counts of the pages, and only keeps a buffer whose page was watched before and after |
| [#4461](https://github.com/zortos293/Lichii/pull/4461): dispatches dropped because their list slot was let go | st0ve-b0t | not needed | Ember has no such check |
| [#4264](https://github.com/zortos293/Lichii/pull/4264): a wait inside a render pass loses the writes before it | danieljesus | not needed now | Ember only puts such a wait off with `EDEN_NX2_DEFER_WFI=1`, which is off. The switch must not become a default without this. Tested for Lichii on an RX 6950 XT: it works, and a [case it misses](https://github.com/zortos293/Lichii/pull/4264#issuecomment-8303405675) is reported with a test |
| [#1242](https://github.com/zortos293/Lichii/pull/1242): Windows' segment heap | lalitshankarch | taken, as a manifest of its own | Closed there for lack of measurements. AMD's shader compiler waited for the old heap's lock: [1.6 to 2.4 times as many shaders ready](RESULTS.md) after the same time, no difference in play. It also brought a write behind the end of a buffer to light (`one_follower.cpp`, from Fritchii) |
| [#3783](https://github.com/zortos293/Lichii/pull/3783): image transitions are ordered against the accesses around them | danieljesus | taken | The same gaps were here: after a copy, nothing made the next draw wait for the source image. No wrong picture was seen from them. Ember's stages in `CopyImage` were wide enough already. Its test needs a fixture Ember doesn't have |
| [#4259](https://github.com/zortos293/Lichii/pull/4259): depth and stencil barriers name both aspects | danieljesus | not needed | Only on cards without `S8_UINT` or stencil export, which Radeon has |
| [#4218](https://github.com/zortos293/Lichii/pull/4218): packed depth and stencil uploads | danieljesus | already here; test taken | Tested for Lichii on an RX 6950 XT: one of its tests failed. The cause is a barrier that AMD's Windows driver needs wider, in Ember too. [Reported with the fix](https://github.com/zortos293/Lichii/pull/4218#issuecomment-8305758730) |
| [#4455](https://github.com/zortos293/Lichii/pull/4455): guest memory counts against the Windows limit only once it is used | zortos293 | watched | Worth having on PCs with a small page file. Lichii itself waits for game runs before it merges |
| [#4308](https://github.com/zortos293/Lichii/pull/4308): motion controls through Steam Input | ffosilva | watched | Mostly for Linux and the Steam Deck. Large, and not tried on Windows by its author |
| [#4312](https://github.com/zortos293/Lichii/pull/4312): vertex and fragment programs built ahead as pipeline libraries | zortos293 | watched | Needs pipeline libraries, which crash AMD's Windows driver on some RX 5000 and 6000 cards. Ember's own list (`nx2_predict.h`) builds whole pipelines from the same files |
| [#4499](https://github.com/zortos293/Lichii/pull/4499) with [#2470](https://github.com/zortos293/Lichii/pull/2470): padded targets looked up at the width the game draws | zortos293, DuskDarf1 | taken, off for Ocarina | Saves copies between two images of one target when the game sizes its picture itself, and lets FSR see the real scene width. On for Donkey Kong Bananza, as in Lichii. For Ocarina `FRITCHII_PADDED_TARGETS=2` turns it on until it is measured here |
| [#1868](https://github.com/zortos293/Lichii/pull/1868): a padded shadow map is drawn as the square it is | zortos293, RsMan-Dev | not needed | Fritchii clears those maps at their exact size already |
| [#4488](https://github.com/zortos293/Lichii/pull/4488): a large ASTC array that is stored re-compressed is uploaded whole after a write | danieljesus | taken | The fault was here too, and concerns every Radeon: none of them reads ASTC itself. A game that rewrote one layer of an array of 64 MiB or more could show a broken texture or crash. Its test needs a fixture Ember doesn't have, so it is checked by reading only |
| [#4487](https://github.com/zortos293/Lichii/pull/4487): watched pages of a layer after a faulted write | danieljesus | not needed | Only where games run on the processor itself (ARM, Apple) |
| [#4489](https://github.com/zortos293/Lichii/pull/4489): a DMA copy over an image in several pieces | danieljesus | not needed | The function it corrects came to Lichii later and isn't in Ember |
| [#4497](https://github.com/zortos293/Lichii/pull/4497): Ocarina's *No sharpening* at every picture size | zortos293 | watched | The gap is here too: the option only acts when the game draws at the output's size. The request's program numbers belong to another update of the game and were not checked here. With FSR, the recommended setup, the option plays no part |

## Looked at in parts

**[Lichii #4396](https://github.com/zortos293/Lichii/pull/4396), cold shader cache hitches, `d470f2e12c`, Zortos.** Nothing taken. Its numbers are from an NVIDIA L4 (theirs).

| Part | In Ember? | Needs Lichii's render thread? | Changes SPIR-V or keys? | Decision |
| --- | --- | --- | --- | --- |
| 500 µs limit per pipeline, no second wait in later frames | The problem doesn't exist here. A draw is skipped at once, or waits once until its pipeline is built. The optional budget (`FRITCHII_PIPELINE_WAIT_BUDGET`, off on AMD) also remembers a pipeline that timed out | no | no | present |
| Depth-only draws into targets with a history are skipped | Yes: `FRITCHII_ASYNC_REDRAWN_DEPTH`, on for AMD | no | no | present |
| Shared shader functions marked DontInline | no | no | **SPIR-V** | left out: every prepared pipeline would be built again |
| Fast linking for mesh pipelines | no | no | pipeline creation | left out: native mesh shaders are not the default on AMD |
| Native mesh draws built in the background | no | no | no | left out, same reason |
| Waiting only for pure occlusion probes | Ember waits for every draw that counts samples in the depth path | no | no | left out: tied to the mesh part |
| No stall when the build queue is full; emission deferred on partial stage hits | 6.5 has its own translation queue and no such stage cache | no | no | left out |
| Render target history table | 6.5 asks its texture cache | **yes** | no | left out |

**[Lichii #3206](https://github.com/zortos293/Lichii/pull/3206), Water Temple GPU spikes, `0f13dd08c9`, Zortos.** Nothing taken. None of it changes SPIR-V or keys, and only the
table of bound buffers is tied to Lichii's split.

| Part | In Ember? | Decision |
| --- | --- | --- |
| Inline writes reach the buffer cache with *Skip CPU Inner Invalidation* on | No, the fault is here too. The setting is off by default | later, if Ember ever recommends that setting. Until then: leave it off |
| Semaphore waits that don't drain the GPU thread | Yes, in 6.5's own form (`EDEN_NX2_SEM_FAST`, queued releases, waits for the noted writers only) | present |
| Fast path for constant buffer binds, macro parameters without a copy | 6.5's front has other records and its own lean macro path | left out: a rewrite, not a port |
| 64 pages instead of 8 in the dirty page cache | 6.5 has no such cache. It remembers the last block per core | present in another form |
| Idle on the switch fiber; no context reload for the same thread | no | left out: saves a copy of about 800 bytes and two fiber switches per sleep, and a wrong reload corrupts a guest thread. Needs a profile that shows it |

**[Lichii #4322](https://github.com/zortos293/Lichii/pull/4322), the parts not taken, and [#1531](https://github.com/zortos293/Lichii/pull/1531), `aab5393019`, Zortos.**

| Part | Decision |
| --- | --- |
| Guest and GPU threads on separate core complexes | left out: our target has one |
| Three-operand AVX scalar math; X reads take W writes; values spilled to free registers (#1531) | later: they work and pass the tests, but each gave less than 3% (synthetic). Together with the integer part: 8–11% in two loops, against 4–7% for the integer part alone. Worth one A/B test in the game |
| Copies to free registers (#1531) | left out: no gain on top of the others |
| Single-jump branches, fused compares, cold code for NaNs, fewer lane clears | left out: they build on #1531. 6.5 has its own flag branches, links and cold code |

**[Lichii #4407](https://github.com/zortos293/Lichii/pull/4407), faster render thread, `d3705ab600`, Zortos. Merged on December 31, 2026.** Theirs, on an NVIDIA L4: +20–27% in Ocarina of Time.

| Part | Decision |
| --- | --- |
| Clock reads | adapted, see above |
| Render thread: longer spin, ring buffer rewind, posted fences | left out: needs Lichii's render thread. 6.5 has its own third GPU thread |
| Uniform buffers without a copy, tracked-clean pages | left out: needs Lichii's buffer cache |
| Flat map for compute programs | left out: 40–50% faster lookups, but only a few ns each (synthetic) |
| Page filter, pending query table | left out: 6.5 has another filter and no such table |

## Later

| Change | Commit | Author | Needs | Hardware | Risk | What we know | Look again when |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [Lichii #3798](https://github.com/zortos293/Lichii/pull/3798): keep often rewritten pages protected | `537e8b15d0` | Zortos | care with 6.5's read traps | all | medium: code that faults there loses fast memory access | Review. The best candidate for an A/B test | a test scene can be measured |
| [Lichii #3405](https://github.com/zortos293/Lichii/pull/3405): render thread on AMD's Windows driver | head `e1482cc697`, **open** | Hugo (Reiixan) | a Lichii base | AMD, Windows | low on Lichii | Theirs, RX 6650 XT, one session each: 46.3 → 51.3 fps at the same video memory budget, 10.5 → 3.7 frames over 33 ms per 10 s. One line, but it switches on Lichii's thread, not 6.5's | it is merged. It decides which base is better |
| [Lichii #3380](https://github.com/zortos293/Lichii/pull/3380): AMD Anti-Lag 2 | head `d9962ae3a1`, **open** | recidivism1233-droid | calls per frame, before input is read and at present | AMD with `VK_AMD_anti_lag` | medium: pacing | Review: it turns the mode on once and never marks a frame, so the driver has no point to delay. Its author didn't build it. Anti-Lag delays the processor when the graphics card is the limit; in our scenes the processor is | it marks frames, with latency numbers |
| [Lichii branch](https://github.com/zortos293/Lichii/tree/amd-pipeline-host-memory): error instead of a crash when a pipeline build runs out of memory | `0c75df58e9`, not merged | zortos293 | driver allocator hooks | AMD, Windows | medium: every driver allocation | Review | a crash in `amdvlk64.dll` during a build |
| [Lichii #4282](https://github.com/zortos293/Lichii/pull/4282): images return from system memory | `09c600628a` | RSLLES | rework for 6.5's allocator | cards short of video memory | medium | Merged January 1, 2027. Only its description was read | images in system memory show up in a log |
| [Eden #4839](https://git.eden-emu.dev/eden-emu/eden/pulls/4839) and Eglantine `f6756fca5f`: present thread doesn't wait for unsent work | `3c303d6bb9` | brickframe; Djihads80 | nothing | all | low | 6.5 has the fix, but waits up to 20 ms first. That could lengthen a hitch in Mailbox mode | a log shows "present: wait for the image's last tick" |
| [Eden #4759](https://git.eden-emu.dev/eden-emu/eden/pulls/4759): counter reports without a fence | `664d48a1e5` | kadenm | check against 6.5's own reports | all | medium | Review: 6.5 lacks it. Fixes a hang in Borderlands 2 (theirs) | a game hangs waiting for a query |
| [Eden #4736](https://git.eden-emu.dev/eden-emu/eden/pulls/4736): order of occlusion results | `8aeb5cdd3d` | xbzk | check against 6.5's own reports | all | medium | Not assessed in depth. Fixes flicker in one game (theirs) | objects flicker by occlusion |
| [Lichii #3830](https://github.com/zortos293/Lichii/pull/3830), [#3849](https://github.com/zortos293/Lichii/pull/3849): driver crashes | `f24214b7c1`, `3672b6acc4` | Zortos | port by hand; changes shaders | RDNA 3 and 4 | medium | Conflicts with 6.5 | someone with such a card reports a crash |
| [Lichii #3627](https://github.com/zortos293/Lichii/pull/3627): alpha to coverage follows its register | `ab509d6f51` | Daniel Jesús Martín Flores | a port by hand | all | low | 6.5's table has the same double entry. Its author saw no effect in any game. `EDEN_NX2_A2C_REFRESH=1` records it at every draw | edges of leaves or fences look wrong |
| [Lichii #2742](https://github.com/zortos293/Lichii/pull/2742): blend enables follow the target's format | `9bcfae2985` | Zortos | #2738 | all | low | Conflicts with 6.5. Not checked whether 6.5 has the fault | a report points to it |

## Present in 6.5

| Change | Commit | Author | Note |
| --- | --- | --- | --- |
| [Eden #4752](https://git.eden-emu.dev/eden-emu/eden/pulls/4752): no GPU wait after an ASTC decode | `58304586d4` | brickframe | 6.5 only submits. `EDEN_NX2_ASTC_FLUSH=0` brings the wait back |
| [Eden #4859](https://git.eden-emu.dev/eden-emu/eden/pulls/4859): wait for idle as a memory barrier | `f12e69d966` | John | Same barrier |
| [Eden #4822](https://git.eden-emu.dev/eden-emu/eden/pulls/4822): smaller patch table | `40895a4a1e` | John | 6.5's entries are smaller still |
| [Eden #4807](https://git.eden-emu.dev/eden-emu/eden/pulls/4807): async ASTC decode into a deleted image | `0ffa9605f4` | brickframe | 6.5 cancels such decodes |
| Eglantine: retry a rejected pipeline cache empty | `5b0feb5b38` | PastaLaPate | Same behaviour for the main cache |
| Eglantine: no fused ASTC transcode on AMD's Windows driver | `64e83d53c3` | PastaLaPate | 6.5 has no fused pass, so no fault. **Lichii has one (off by default): keep it off on AMD** |
| [Fritchii #29](https://github.com/Frizti/Fritchii/pull/29), [#61](https://github.com/Frizti/Fritchii/pull/61) | – | see there | #61 is off by default |
| [Lichii #2866](https://github.com/zortos293/Lichii/pull/2866): wait on the newest query only | `60afd4c0ea` | NoobOFN | 6.5 does it on AMD. The change adds Intel |
| [Lichii #2745](https://github.com/zortos293/Lichii/pull/2745): memory kept free for a scene change | `b539d213fa` | Komar | 6.5 keeps 2.5 GiB free on cards with a budget of 10 GiB or more |

## Left out

| Change | Commit | Author | Reason |
| --- | --- | --- | --- |
| [Fritchii #75](https://github.com/Frizti/Fritchii/pull/75): Direct NVN | head `b00b6c3102`, **open** | Marc Lemieux (marclemieux64) | A second renderer: 38,858 new lines. Its 8 ms pipeline wait works only there. It changes shaders, so everything is prepared again. Open issues: sparkling foliage, a 430 ms hitch after loading (theirs) |
| [Fritchii #83](https://github.com/Frizti/Fritchii/pull/83): built-ins for game 1.0.0 | – | see there | Untested by its author, and we can't check its addresses |
| [Lichii #3652](https://github.com/zortos293/Lichii/pull/3652): storage buffer pass | `d89cdbc72d` | Zortos | Same output, 3–6% in one pass, within the spread between runs |
| [Lichii #3650](https://github.com/zortos293/Lichii/pull/3650): four-phase translation | `1d486c200f` | Zortos | 6.5 has its own translation queue |
| [Lichii #3675](https://github.com/zortos293/Lichii/pull/3675), [#3682](https://github.com/zortos293/Lichii/pull/3682): reuse compare flags | `b65df67998`, `cd63011b9f` | Head (NNHeadPOV) | Narrow patterns, and 6.5 reuses flags itself |
| [Lichii #3677](https://github.com/zortos293/Lichii/pull/3677), [#3683](https://github.com/zortos293/Lichii/pull/3683): recompiler | `0e634f26ca`, `d41e12ca11` | Head (NNHeadPOV) | Need options 6.5 doesn't have |
| [Lichii #2886](https://github.com/zortos293/Lichii/pull/2886), [#4105](https://github.com/zortos293/Lichii/pull/4105), [#2536](https://github.com/zortos293/Lichii/pull/2536) | `4aa0ca5d9a`, `640d7a5bf6`, `9701b9ca2d` | Zortos; Liam McFadden | 6.5 lacks the code they change |
| [Lichii #3246](https://github.com/zortos293/Lichii/pull/3246), [#3229](https://github.com/zortos293/Lichii/pull/3229), [#2466](https://github.com/zortos293/Lichii/pull/2466): performance series | `cc549b0d15`, `53e049bf50`, `489f2f877c` | Zortos | Built on Lichii's own structures |
| [Lichii #2492](https://github.com/zortos293/Lichii/pull/2492), [#2738](https://github.com/zortos293/Lichii/pull/2738): render passes | `1deca9395b`, `3f14d7d3a1` | Daniel Jesús Martín Flores; Zortos | Built on Lichii's own structures |
| [Lichii #3578](https://github.com/zortos293/Lichii/pull/3578), [Lichii #4126](https://github.com/zortos293/Lichii/pull/4126), [Lichii #4003](https://github.com/zortos293/Lichii/pull/4003) | `34cf627b24`, `0832b7e371`, `227ceba35a` | wangdage; Zortos | They repair parts that 6.5 doesn't have: buffer arena, replay allocations, mesh output arenas |

## Seen, not assessed

These conflict with 6.5 as they are. Nobody has checked what they would bring.

- Lichii, buffers and memory: [#2556](https://github.com/zortos293/Lichii/pull/2556) `265799b3fc`, [#2483](https://github.com/zortos293/Lichii/pull/2483) `3f77c820c8`, [#2465](https://github.com/zortos293/Lichii/pull/2465) `79fe2c9494`
- Lichii, mesh fallback: [#2826](https://github.com/zortos293/Lichii/pull/2826) `5473dd0982`
- Lichii, ASTC on the processor: [#3722](https://github.com/zortos293/Lichii/pull/3722) `09433cc48f`, [#3723](https://github.com/zortos293/Lichii/pull/3723) `ba5107024c`
- Lichii, clock: [#4040](https://github.com/zortos293/Lichii/pull/4040) `dffae9ccf7` (GPU time stamps when the clock setting changes in the game)
- Eglantine, only for its Direct NVN renderer: `937a9412bf` (mesh shaders through compute on AMD), `2ff0c143c9` (geometry stages on AMD), `f58ef08dcb` (fast-linked pipelines)
- Eglantine, only for Mario Kart World or small cards: `a42d785a85`, `b7ffbfc99f`
- Eden, leaks and textures: [#4845](https://git.eden-emu.dev/eden-emu/eden/pulls/4845) `80b718a6da`, [#4823](https://git.eden-emu.dev/eden-emu/eden/pulls/4823) `9d741186ac`, [#4546](https://git.eden-emu.dev/eden-emu/eden/pulls/4546) `467ab6441a`

Eglantine and Eden were searched by commit title (AMD, pacing, pipeline cache, sync). A change with another title can be
missing here.

## If Ember moves to a newer Lichii

What each of our own features needs there. Checked against Lichii `7358caea14`.

| Feature | Contact points | Work |
| --- | --- | --- |
| A held draw builds its own pipeline; priority boost | `pipeline_build.h`, `ConfigureDraw` | Drop it: Lichii's job queue already moves a build that a draw waits for to the front |
| Depth pre-pass draws skipped on AMD | `EvaluatePendingDrawAction` | Drop it: #4396 does this |
| Clock reads, recompiler half | `a64_emit_x64.cpp`, `rdtsc.h` | Small. Lichii has the other half since #4407 |
| SSA block values on by default | `ssa_rewrite_pass.cpp` | Drop it: Lichii always does this |
| Auto Setup, Adaptive Tuning | `frame_samples.h`, `frame_budget.h`, `vk_present_manager.*`, `present.h`, `shader_notify.h`, `hid_core`; the settings `ember_setup`, `ember_tuning`, `oot_fps_asked`, `occlusion_speedup`, `vulkan_device_name` | Large: Lichii has none of those settings. The decisions (`ember_plan`, `ember_tuning`) can move as they are |
| Home page, theme, overlay | `src/yuzu/fritchii/` | Large: Lichii has another interface, in `src/lichii/` |
| Data folder, import, updates | `path_util`, `profile_migration`, `profile_import`, `update_checker` | Medium |
| Settings replaced in one step | `common/fs/atomic_file.*`, `frontend_common/config.cpp` | Small |
| Zen 3 build, AVX2 message | `CMakeLists.txt`, `cpu_check.cpp` | Small |
| Even frame cadence (off) | `vk_present_manager.*`, `vk_host_pacer.*` | Medium: Lichii's pacing is different |
| Fritchii's own work: third GPU thread, recompiler options, shader preparation, smooth camera | all `FRITCHII_*` switches | Lichii has none of it. This is the real price of the move |
