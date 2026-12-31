# Contributing to Ember

Ember is for Windows 11, AMD Radeon (RX 6000 or newer) and Ryzen 5000 or newer. Changes that help those PCs fit here. Support
for other systems belongs in [Fritchii](https://github.com/Frizti/Fritchii) or [Lichii](https://github.com/zortos293/Lichii),
and so do fixes that help everyone: we pick them up from there.

## A change we can take

- **One topic per commit**, so that it can be reverted alone.
- **An off switch** if it changes how a game runs.
- **Evidence.** For speed: before and after on the same PC, driver, settings and spot in the game, several runs each, with the
  numbers. Say what you didn't test. "Feels smoother" is a good reason to measure, not a result.
- **Its origin**, if you took it from somewhere: `git cherry-pick -x`, and a row in [PATCHES.md](docs/ember/PATCHES.md).
- **No hidden trade.** Skipped effects, lower accuracy or a longer input delay must be named.

The `ember-windows` workflow builds pull requests and runs the tests.

## What can't be in this repository

- Games, keys, firmware, or links to them.
- Frizti's `*.nx2recipe` files, or anything made from them.
- Code from leaked or proprietary sources.
- Logs or screenshots with somebody's user name or folders in them.

By contributing you agree that your work is under GPL-3.0-or-later. Say so if a tool or an AI wrote part of it. You answer for
the change either way.
