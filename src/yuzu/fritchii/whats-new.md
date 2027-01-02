## Ember v1.0

Ember is an unofficial build based on Fritchii 6.5, tuned for Windows 11 PCs with an AMD Radeon graphics card and a recent AMD Ryzen processor. It is not made or supported by Fritchii's author: please report problems to Ember only (Help > Report a Problem).

### Good to know
- **Ember keeps its data in its own folder.** Your Fritchii, Lichii or Eden folder is never changed. To bring your settings, saves and system files over, choose **Help > Import from Another Emulator Folder...**: they are copied, and you pick what.
- **The first visit to an area can stutter more than in the official Fritchii 6.5.** Shaders are built as the game needs them and kept on disk, so it gets smoother as you play.
- Ember needs a processor with AVX2 (every AMD Ryzen has it).

### New in Ember
- **Mouse and keyboard for Ocarina of Time 2.0.0**: look around and aim with the mouse, as in a PC game. Turn it on in Tools > Mouse and Keyboard.
- **Auto Setup** picks settings for your PC on the first start. It also reads AMD Software and says if something there costs smoothness. Run it again any time from the home page.
- **Controllers**: Switch 2 Pro Controller over Bluetooth, Joy-Con 2, DualSense haptics, trigger rumble, and a controller that comes back keeps its player.
- **Earlier Saves** (Help > Saves) keeps copies of a game's saves around every start, and puts one back when you ask.
- **Performance Report** shows how your last sessions really ran, menus and breaks left out, and compares two of them.
- **Settings History** keeps a copy whenever your settings change, says what changed, and brings any of them back.
- **Adaptive Tuning** can suggest a better picture size after you have played. You decide.

### What changed since Fritchii 6.5
- The window filter's Auto setting no longer flips between two filters from one frame to the next.
- Games that copy command lists on the GPU, such as Hyrule Warriors: Age of Imprisonment, need fewer GPU barriers for it.
- The processor emulation does less work for reciprocal and square root estimates and for long runs of register copies, and one division instruction no longer raises false errors.
- Closing a game while its shaders are still being prepared no longer hangs.
- When a closing game gets stuck for another reason, Ember waits longer for it, then ends instead of freezing the window.
- Switching the monitor off no longer ends the game.
- Updates come from Ember's own page, and every download is checked against its published SHA-256 before it is installed.

### Thanks
Ember stands on the work of Frizti (Fritchii), zortos293 (Lichii), the Eden and yuzu projects and everyone who contributed to them. Shader precompile system by Frizti (Fritchii).
