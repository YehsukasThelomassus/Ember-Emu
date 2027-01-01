# The optimization profile

A profile tells the compiler which code runs often (profile-guided optimization, PGO). The build uses
`ember-windows.profdata` if it is there, else `lichii-windows.profdata`.

## ember-windows.profdata

- **Origin:** trained on Ember (commit `c1ea5542ff`, 2027-01-01) in Ocarina of Time, about two minutes of start, loading and
  play, on a Ryzen 7 5700X3D and a Radeon RX 6950 XT. Merged with Lichii's profile below, which counts a third as much, for
  the code that the short run did not reach.
- **SHA-256:** `6a3a82f25503cb73002ef75203c6c2b54b4e6ed345b5257bf5f9da6abed09c31`
- **Content:** function names and how often their parts ran. No game data, no paths or names from the PC it was trained on.
- **Not measured yet:** whether it makes Ember as fast as the official Fritchii 6.5 package.

## lichii-windows.profdata

- **Origin:** [zortos293/Lichii](https://github.com/zortos293/Lichii), commit `6eb495b0d22ee1c5800dff0dc5b5c656c5ae2aa4`
  (2026-12-06), file `lichii-windows.profdata`, unchanged.
- **SHA-256:** `9fa2815e312e9dc52dd71ea3f11a19a1ed96a6d9d4c073d8fcc4ac5a02850ce0`
- **Licence:** published in Lichii's GPL-3.0-or-later repository, and used here under those terms.
- **Content:** counts of how often functions and branches of the emulator ran, recorded by Lichii from about six minutes
  of play (their `docs/CI.md`). It holds function names and numbers, no game data.

## What Lichii's can and cannot do here

It was trained on Lichii's code. A function gets its profile only if Ember's version is the same. Code that only
Fritchii has (such as `one_follower.cpp`) gets none and is optimized as in a normal build. Every build prints the match
in its job summary. The official Fritchii 6.5 package was built with a profile of its own that is not in its source tree,
so a rebuild can be slower than that package in Fritchii's own hot paths. Only a measurement in the game settles it.

## Two rules the build follows

- Same compiler as the training: clang-cl 22.1.8 (`tools/windows/install-llvm.ps1`).
- Same source path as the profile: `D:\a\Lichii\Lichii`. clang-cl hashes the path into the names of anonymous
  namespaces, so sources compiled elsewhere lose those functions.

## Training one for Ember

1. Run the `ember-windows` workflow with `pgo_train` set and download the `-instrumented` package.
2. Set `LLVM_PROFILE_FILE` to `<folder>\ember-%m-%p.profraw`, play the scenes that matter for about six minutes, and quit
   through the menu. The counters are written only on a normal exit.
3. Merge with LLVM 22.1.8: `llvm-profdata merge --instr -o own.profdata <folder>`, then
   `llvm-profdata merge --instr --weighted-input=3,own.profdata --weighted-input=1,lichii-windows.profdata -o ember-windows.profdata`.
4. Search the result for private names and paths, and compare both builds in the same place in the game before keeping it.
