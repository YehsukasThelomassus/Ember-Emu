# Changelog

The release workflow uses the section of the version it publishes as the release notes.

## 1.0

The first release: an unofficial build based on Fritchii 6.5, for Windows 11 PCs with AMD Radeon graphics and a processor
with AVX2.

### Changed since Fritchii 6.5

- The processor emulation does less work for reciprocal and square root estimates, for long runs of register copies and
  for long conditional blocks. One division instruction no longer raises false errors.
- Fewer GPU barriers in games that copy command lists on the GPU.
- The window filter's Auto choice can no longer flip between two filters from frame to frame.
- A game that gets stuck while closing no longer freezes the window for good.
- Ember has its own data folder and never changes a Fritchii, Lichii or Eden folder. Updates come from this repository and
  are checked against their published SHA-256.

### Good to know

- **More stutter than the official Fritchii 6.5 the first time you see an area.** Its shader recipes may not be used in
  other builds. Shaders are kept on disk, so it gets smoother as you play.
- Nobody has compared the frame rate with the official build yet, so we claim no gain.
- The files are not code-signed, so Windows shows a warning on the first start.
