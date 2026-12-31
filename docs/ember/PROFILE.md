# The optimization profile

`lichii-windows.profdata` tells the compiler which code runs often (profile-guided optimization, PGO).

- **Origin:** [zortos293/Lichii](https://github.com/zortos293/Lichii), commit `6eb495b0d22ee1c5800dff0dc5b5c656c5ae2aa4`
  (2026-12-06), file `lichii-windows.profdata`, unchanged.
- **SHA-256:** `9fa2815e312e9dc52dd71ea3f11a19a1ed96a6d9d4c073d8fcc4ac5a02850ce0`
- **Licence:** published in Lichii's GPL-3.0-or-later repository, and used here under those terms.
- **Content:** counts of how often functions and branches of the emulator ran, recorded by Lichii from about six minutes
  of play (their `docs/CI.md`). It holds function names and numbers, no game data.

## What it can and cannot do here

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
3. Merge with LLVM 22.1.8: `llvm-profdata merge --instr -o ember-windows.profdata <folder>`.
4. Point the workflow at the new file, and compare both builds in the same place in the game before keeping it.
