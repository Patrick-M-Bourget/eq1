# eq1

Real-time EQ plugin (VST3, AU, AAX, CLAP and Standalone) for macOS Universal and Windows x64, built on JUCE 9. Vocabulary is in `GLOSSARY.md`; design decisions are in `docs/adr/`.

## Layout

- `engine/` is the DSP Engine: plain C++ with no dependency on JUCE.
- `plugin/` is the Plugin Shell: the JUCE layer that maps host parameters to Engine settings.
- `tests/engine/` tests the Engine through its public interface; `tests/plugin/` drives the Plugin Shell like a host; `tests/host/` loads the built plugins through their format wrappers, as a DAW does.

## Build and test

plugkit's check harness, `scripts/check.sh` in plugkit's checkout at the tag `plugkit.conf` pins (`.deps/plugkit-src` once CMake has fetched it), runs from eq1's root everything CI runs on main (a pull request skips ThreadSanitizer and macOS plugin validation). eq1 keeps no copy: its settings for it are `plugkit.conf` (plugkit's README.md, "Per-plugin config"). It:
- checks that every doc section cited in code exists;
- builds every format (macOS Universal or Windows x64);
- runs the Engine and Plugin Shell tests;
- measures the Engine's CPU load against its budget (`docs/performance.md`);
- runs the Engine tests under ThreadSanitizer (macOS only);
- validates the plugins with pluginval (at every supported sample rate), auval and clap-validator, and checks Sidechain routing through the VST3 and AU wrappers.

Run one part with `scripts/check.sh docs|build|test|cpu|tsan|validate`. `asan`, not part of the full run, runs the Engine and Plugin Shell tests under AddressSanitizer and UndefinedBehaviorSanitizer (macOS only; where the toolchain's AddressSanitizer hangs at startup, under UndefinedBehaviorSanitizer alone). CMake fetches the dependencies (JUCE, clap-juce-extensions, Catch2) into `.deps/`. The validators are fetched there too, with an authenticated `gh`.

plugkit's `scripts/ci-timings.sh <run-id> [attempt]` prints how long each CI job and step took, and why a job never started.

Run plugkit's `scripts/install-hooks.sh` from eq1's root once per clone: its pre-commit and pre-push hooks block a commit or push whose build or tests (all but the slow response grids) fail. A rebase skips the pre-commit hook; the pre-push hook catches what it rewrote.

Plugins land in `build/plugin/eq1_artefacts/Release/`. AAX is built unsigned and can only be loaded in Pro Tools Developer.

For Bell Q conversion, treble response measurements and VST3 tests see the [Bell comparison](docs/dsp/bell-audit.md). Filter design notes are in `docs/dsp/filter-design.md`, with a Python lab for trying designs in `tools/filter-lab/`.
