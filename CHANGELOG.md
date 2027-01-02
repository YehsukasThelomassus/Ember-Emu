# Changelog

The release workflow uses the section of the version it publishes as the release notes.

## 1.0

The first release: an unofficial build based on Fritchii 6.5, for Windows 11 PCs with AMD Radeon graphics and a processor
with AVX2.

### Changed since Fritchii 6.5

- **Auto Setup:** on the first start, one window looks at your PC and offers Recommended, Best picture or Highest frame rate.
- **Adaptive Tuning:** after some play, Ember can suggest a better picture size. It changes nothing by itself unless you allow it.
  Menus, pauses and a game left alone don't count as play.
- **Performance Report** (Tools): how your last sessions really ran. Average, 1% and 0.1% low, stutters with their likely
  cause where Ember knows it, other programs that take the processor among them, what helps, and what held the frame rate back. Two sessions can be compared side by side. "Copy as Text"
  holds no names or folders.
- **Settings History** (Tools): a copy whenever your settings change, what changed in plain words, and one click back. The
  last 100 copies are kept and can have names. If your settings can't be saved first, nothing is restored or reset.
- **Earlier Saves** (Help > Saves): Ember copies a game's saves when you start it and when you close it, if they changed. Pick
  one to go back; the saves of now are copied first. The copies stay on your PC.
- If a game ended by itself twice in a row, Ember asks at the next start and shows the ways back: settings, saves, log.
- Saves > Export, Import and Copy use the save folder from your settings. Before, a save folder of your own was overlooked.
- **Overlay:** View > 1% Low shows the 1% low of real play, and a small word while a menu or a game left alone isn't counted.
- **Mouse and keyboard** (Tools), off by default, for Ocarina of Time 2.0.0: the mouse turns the camera and aims, with 14
  speeds and optional acceleration. A ready-made key layout is one click, and so is the way back to your own bindings.
- **Ocarina of Time on Radeon:** the game lets the graphics card decide which objects to draw, and how much of each. On Radeon
  cards Fritchii 6.5 has to read that answer back before it can go on. Ember leaves it on the card. The quiet place we
  test in has over two thousand such draws a second.
- A copy the game sends every frame to a place that doesn't exist no longer makes the emulated graphics card wait for
  everything before it.
- Shorter waits for new shaders when many are built at once. On AMD, a new object may appear a moment later instead of
  holding up the frame.
- Settings are saved in one step, so a crash can't leave a damaged settings file.
- The processor emulation does less work for reciprocal and square root estimates, for long runs of register copies and
  for long conditional blocks. One division instruction no longer raises false errors.
- New shaders are translated with less work, and common integer code of the game becomes shorter x64 code.
- Fewer GPU barriers in games that copy command lists on the GPU.
- Fewer long frames when the camera turns in Ocarina of Time: large images on their way back to the game's memory are spread over
  several frames. In our test place the 0.1% low rose from 52 to 67 frames per second. The average stayed the same.
- On Radeon cards under Windows, depth images with stencil and several sizes keep their contents when they are loaded or copied.
- Above 1x resolution, depth images with stencil are scaled from the right picture on AMD. Before, what a game had drawn
  there could get lost, seen as black squares in some games.
- Images are no longer drawn into before Vulkan knows their layout. That concerned multisampled images and, above 1x
  resolution, the ones the driver can't scale itself.
- Above 1x resolution, an image whose larger copy gets no video memory stays at its normal size. Before, the game ended.
- A full disk can no longer replace the driver's pipeline cache with a damaged one.
- The window filter's Auto choice can no longer flip between two filters from frame to frame.
- Closing a game while its shaders are still being prepared works. In 6.5 that could hang for good. If a game gets stuck
  while closing for another reason, the window no longer freezes with it.
- Aiming with the mouse is direct: slingshot, bow and hookshot now follow the hand instead of an imitated stick with its
  dead zone and top speed. Ember passes the mouse to the game's own motion aiming, so every view that uses it works the
  same way. Left click shoots while right click aims, and aiming has a speed of its own. Needs the game's option "Aim
  with Motion Controls" (on by default). Not yet tried in the game.
- Shift+Esc asks to quit in the game too when an analog keyboard sends Shift as a gamepad button.
- "Only the mouse buttons" also gives the d-pad back when it belonged to the ZeldaMouse helper.
- Buttons that belong to the ZeldaMouse helper no longer fail without a word. The helper does not know Ember by name, so
  Ember says which buttons are affected, and its own mouse support no longer stays off for a helper that does not serve it.
- Stopping a game and starting one again in the same window no longer reuses graphics memory of the first session. In 6.5
  that could crash the driver or show wrong pictures.
- A monitor that is switched off no longer ends the game or stops it from starting (AMD's Windows driver). Switching or
  unplugging one while playing should only cost a few pictures. Not yet tried with every kind of switch.
- When the graphics driver refuses work because memory is short, Ember waits for the card and tries again before it gives up.
- Aimed at stutter, and not yet measured in the game: large textures stay on cards with 14 GB or more, a compute shader that
  isn't ready no longer stops the game, large textures are decoded in smaller steps, and less work interrupts the game's threads.
- Large texture arrays that a game changes layer by layer can no longer break on Radeon cards (Lichii's danieljesus found it).
- Shaders now wait for texture uploads and copies in every case. Before, a texture could be read a moment too early.
- Ocarina of Time: the temporal upscaler stays on in views where it used to fall back to the game's own, and the item menu
  should close without a black flash above 60 fps.
- Ember makes its own list of shaders to prepare. Once it has seen a little of your play, the next start reads the shaders in
  your own copy of the game, works out which ones belong together, and prepares them on the "Preparing shaders" screen.
  "Play now" skips the wait. With Ocarina of Time the list takes about a minute and a half and holds 139,078 pipelines. Preparing all of
  them takes hours, so "Play now" is the normal way. The most likely shaders come first, and it goes on while the game is paused and at
  the next start, but not beside the running game: that cost a tenth to a quarter of the frame rate.
- Preparing shaders is faster on Radeon cards under Windows: 1.6 to 2.4 times as many are ready after the same time. AMD's shader
  compiler had to wait for Windows' old memory heap; Ember now uses the newer one (an idea of Lichii's lalitshankarch).
- A buffer between two graphics threads could be written up to 72 bytes behind its end. 6.5 has the same code.
- Auto Setup knows laptop, workstation and Ryzen AI Max graphics by name. Before, a laptop card such as the RX 6600M got the
  picture settings of a faster desktop card.
- Preparing shaders uses no more threads than the PC has GB of memory.
- **Auto Setup reads AMD Software:** the global settings and those of Ember's own entry. It takes them into account, warns about
  choices that cost smoothness, such as two frame limits at once, says what to set instead, and checks again when you are done.
- **Controllers:** Switch 2 Pro Controller over Bluetooth and USB, Joy-Con 2 over USB or through JoyCon2Link, haptics on the
  DualSense, trigger rumble, and a controller that leaves and comes back keeps its player. All of it from Lichii's work. Tested
  with simulated controllers only.
- Depth images with stencil keep their exact values when a game reads or writes them from the processor. AMD's driver treats
  them in a special way for emulators of this family, and then the values were wrong.
- Sound: after a hitch the sound queue fills up again, so later slow frames are less likely to crackle.
- Radeon: the many small mesh draws of Ocarina of Time no longer interrupt the picture one by one. About 2.7 % more frames per second in
  the place we test in, and less work for the card.
- FSR 3.1.6, and no stall when the picture size changes while playing.
- Many rare faults fixed, most of them by Lichii's authors: crashes and hangs while closing or loading, wrong results in the
  processor emulation, and writes out of bounds in the sound renderer.
- One question or note per start at most, and none of them locks its button any more.
- **Linux, a preview:** GitHub builds and tests an AppImage. Nobody has played with it on a Linux PC with a Radeon card yet. See
  docs/ember/LINUX.md.
- Ember has its own data folder and never changes a Fritchii, Lichii or Eden folder. Updates come from this repository and
  are checked against their published SHA-256.

### Good to know

- **More stutter than the official Fritchii 6.5 in your first session.** 6.5 comes with shader recipes that may not be used in
  other builds. Ember makes its own list, but only from the second start on. The first time, preparing takes a while.
  When a first session has shown Ember enough, it says so after the game and offers to start it again.
- A first comparison with the official 6.5 gave 6.8 % more frames per second in one place on one PC. It is preliminary:
  see docs/ember/RESULTS.md.
- The files are not code-signed, so Windows shows a warning on the first start.
