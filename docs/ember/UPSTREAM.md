# Following upstream

Ember is a short series of commits on top of one Fritchii release. Keep it that way: every change that lands upstream is
one less to carry.

| Project | What we take | Where |
| --- | --- | --- |
| [Fritchii](https://github.com/Frizti/Fritchii) | The base. New releases replace it | branch `v65` for 6.5 |
| [Lichii](https://github.com/zortos293/Lichii) | Single fixes that apply to 6.5 | branch `nx2` |

## Once a week, or before a release

```bash
git remote add fritchii https://github.com/Frizti/Fritchii   # once
git remote add lichii https://github.com/zortos293/Lichii    # once
git fetch fritchii && git fetch lichii
tools/ember/upstream.sh news fritchii/v65
tools/ember/upstream.sh news lichii/nx2 2026-12-31
```

The script lists new commits in the files we change. It changes nothing.

## Taking a fix

1. Read the whole change and its discussion. A title or a claimed gain is not evidence.
2. `git cherry-pick -x <commit>`: this keeps the author and the origin.
3. Check that it doesn't rely on an option or a commit that Ember lacks.
4. Run the tests, and add a row to [PATCHES.md](PATCHES.md).
5. Taken or not, add a row to the [registry](UPSTREAM_REGISTRY.md), so that nobody looks at it twice.

## Moving to a new Fritchii release

1. `tools/ember/upstream.sh dry-run <new release commit>` shows which of our commits still apply.
2. Make a branch from the new release and cherry-pick the series in order. Drop what upstream has now.
3. Read `LICENSES/` again: terms can change. Never take `*.nx2recipe` files along.
4. Set `EMBER_BASE` in the script, the base in PATCHES.md, and `tools/ember/fritchii_only_sources.txt` anew.
5. Build, run the tests, then play the same scene in the old and the new build before publishing.

## When Lichii would be the better base

Lichii moves faster, but its render thread leaves out AMD's own Windows driver (checked December 31, 2026). Look again
when one of these is settled:

- [#3405](https://github.com/zortos293/Lichii/pull/3405): render thread on AMD's Windows driver
- [#3393](https://github.com/zortos293/Lichii/issues/3393): FSR drops out on an RX 6950 XT

[#4407](https://github.com/zortos293/Lichii/pull/4407), a faster render thread, was merged on December 31, 2026. Until #3405
is merged too, AMD's Windows driver gets little of it. What Ember would have to bring along is at the end of the
[registry](UPSTREAM_REGISTRY.md).
