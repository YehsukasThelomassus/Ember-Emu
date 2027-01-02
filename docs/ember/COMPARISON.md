# Ember, Fritchii and Lichii side by side

Read from the source code on January 1 and 2, 2027: Fritchii 6.5 (`61fa4fdda8`), Lichii's main branch (`7358caea14`) and Ember 1.0. "Not
found" means a search found nothing; it is not proof. Only what Ember focuses on is compared. Lichii is ahead elsewhere: it
supports more systems and games, has a newer recompiler, and gets new work every day. If a line is wrong or out of date,
please [tell us](../../../../issues/new/choose).

| | Fritchii 6.5 | Lichii | Ember |
| --- | --- | --- | --- |
| **Mouse in Ocarina of Time 2.0.0** | Mouse panning: movement becomes a simulated stick (`settings.h`, `mouse_panning`) | the same | The mouse turns the game's own camera, from raw movement (`ember_mouse_input.cpp`). Panning is still there |
| Ready-made key layout, and the old one back | Not found | Not found | Yes (`ember_mouse_layout.cpp`) |
| **Controllers:** Switch 2 Pro Controller over Bluetooth, Joy-Con 2, DualSense haptics | Not found | Yes, and RenHDrum, an optional HD rumble engine | Lichii's, without RenHDrum ([list](CONTROLLERS.md)) |
| **Overlay: slow frames** | Lowest recent value (`perf_overlay.cpp`) | 1% low of the last 5 seconds (`performance_overlay.cpp`) | Fritchii's, or the 1% low of real play |
| Whole session | One line in the log, loading included (`perf_stats.cpp`) | No window found | A report that leaves out menus, loading and idle time (`ember_report_window.cpp`) |
| Causes of stutter | Lines in the log | Developer trace in the log (`nx2_stutter_trace.h`) | In the report, or "unknown" |
| Two sessions compared | Not found | Not found | Yes (`ember_report.cpp`) |
| **Ocarina of Time on Radeon:** draws whose size the card itself works out | The processor waits for the number | The processor waits for the number | Counts stay on the card (`vk_mesh_list_pass.cpp`) |
| **Settings for this PC** | Recommended settings, with a question per topic | Recommended settings dialog | One window with three choices (`ember_setup.cpp`); suggestions after real play (`ember_adaptive.cpp`) |
| Saving the settings file | Written in place (`config.cpp`) | In one step (`config.cpp`) | In one step (`atomic_file.cpp`) |
| AMD Software's settings read, with advice | Not found | Not found | Yes (`ember_adrenalin.cpp`) |
| Copies of the saves | By hand, as a file (`saves_window.cpp`) | When a save folder needs repair (`save_recovery.cpp`) | By themselves, when a game starts and ends (`ember_saves.cpp`) |
| Copies of the settings | Last 10, before a reset or the recommended settings (`fritchii_ui.cpp`) | One undo for an import and for recommended settings (`settings_transfer.h`) | Last 100, at every change, with names and what changed (`ember_history.cpp`) |

Ember's overlay, the first form of the settings copies and most of the engine come from Fritchii, and several of its fixes
come from Lichii. [PATCHES.md](PATCHES.md) lists every one.
