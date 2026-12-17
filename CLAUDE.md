# eq1

Real-time EQ plugin (VST3/AU/AAX/CLAP) modeled on FabFilter Pro-Q 4, built with JUCE 9. Use the vocabulary in `GLOSSARY.md`; respect the decisions in `docs/adr/`.

Checks run through plugkit's `scripts/check.sh` at the `PLUGKIT_TAG` that `plugkit.conf` pins, from eq1's root: eq1 has no copy. Once CMake has fetched plugkit it is `.deps/plugkit-src/scripts/check.sh` (its header lists the stages); a doc or comment naming `scripts/check.sh <stage>` means it. Run a few tests with its `focus <regex>` stage.

Filter design (analog targets, decramping, test tolerances): `docs/dsp/filter-design.md`. Try a design in `tools/filter-lab/filterlab.py` before writing C++.

## Agent skills

### Issue tracker

Issues and specs live in GitHub Issues for Patrick-M-Bourget/eq1, via the `gh` CLI. See `docs/agents/issue-tracker.md`.

### Triage labels

Default vocabulary: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.

### Feature workflow

New features: `/grilling` → amend the spec (#1) → `/domain-modeling` for new terms → slice tickets (`needs-triage`) → triage writes each `## Agent Brief`. Tickets come last, never straight from analysis. A brief's DSP numbers come from a `tools/filter-lab/` run, and the brief cites its command.

### Tickets and PRs

Building a ready-for-agent ticket: `docs/agents/builder.md`. Reviewing and merging a PR: `docs/agents/reviewer.md`.

### Worktrees

The main checkout stays on `main`. Work on a branch in its own worktree, with its own `build/`: `git worktree add ../eq1-<ticket> -b <branch> origin/main`. A hook (plugkit's `.claude/hooks/one-branch-per-worktree.sh`, run from `.deps/plugkit-src` once CMake has fetched plugkit) blocks switching branches in the main checkout. An approved change that isn't applied at once, such as a retro's, goes on a branch or a draft PR, where other sessions can see it.

## Map (keep current)

**Keep this section current:** a PR that changes what it describes (views, parameters, plugkit pieces used, build steps) updates it in the same PR. A weekly check opens a small PR for any drift. README.md's "Layout" has the folder-by-folder detail.

- **Views and layout:** One window: plugkit's EQ display (`plugkit::ui::eq::EqDisplay`, with its Hover Card) with Bands as handles; plugkit's Band panel (`plugkit::ui::eq::BandPanel`) under it with eq1's dynamics section sliding out (`DynamicsSection.*`) and eq1's Free Detection Range bar over it (`DetectionRangeBar.*`); `EqBands.*` gives them eq1's 24 Bands (`bandParametersOf`), the rest they ask of eq1 (`EqHostOf`) and its clipboard format; the footer (`FooterBar.*`) with the Analyzer popover and plugkit's Output popover (Output Pan as a ring on Output Gain). eq1 is the suite's reference look.
- **Parameters and IDs:** `plugin/Parameters.cpp` (namespace `eq1::parameters`), ranges in `plugin/ParameterRanges.h` (checked against `tools/filter-lab/filterlab.py` by `check.sh docs`). Per-Band parameters for every Band slot, then the Analyzer, output section and Global Bypass. Shape and Slope are frozen (ADR 0003). Never change an ID, range or default unless the issue says so: sessions, presets and automation depend on them.
- **plugkit pieces used:** `plugin/staple/` keeps eq1's window tokens and Wordmark; from plugkit: EditorShell, Session, PresetLibrary::bundledFactoryPresets, Output popover/readout/meter, HeaderBypass, AnalyzerSpectrum, display layers, the eq1 EQ lift (EqDisplay, HoverCard, BandEditing, BandMenu, BandClipboard, BandParameters, EqHost, BandPanel, DynamicRangeRing), OutputStage, Band (every Band slot's filter, the Solo region and the detectors' range filters), MeanTap (the Analyzer's taps), SlideOutPanel, RangeRing, RangeBar, DisplayRangeChip. Look a piece up in plugkit's `docs/COMPONENTS.md` (UI, with opt-in flags and snippets) or README.md "Every header" at the pinned commit (`.deps/plugkit-src/`).
- **plugkit pin:** `PLUGKIT_TAG=` in `plugkit.conf`, a tag or a full 40-char sha on plugkit's `main`, never a branch. A bump is this repo's own PR; check plugkit's commits between the old and new pin for renamed APIs or saved-state changes.
- **Tracking issue:** [eq1#287](https://github.com/Patrick-M-Bourget/eq1/issues/287) (order of work). eq1 moves onto plugkit in slices tracked by eq1#231. Workflow (take the first unticked item, comment when starting, tick after merge): plugkit's `docs/HANDOFF.md`.

## Building on Linux (the container)

`check.sh` refuses Linux; CI on macOS and Windows is the gate. To build, test and take screenshots here:

```
sudo apt-get install -y libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxcomposite-dev libasound2-dev \
  libfontconfig1-dev libgl1-mesa-dev libcurl4-openssl-dev libgtk-3-dev libwebkit2gtk-4.1-dev ninja-build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --target eq1_engine_tests eq1_plugin_tests
env -u DISPLAY ./build/tests/eq1_plugin_tests "<test name>"
env -u DISPLAY EQ1_SCREENS=/tmp/eq1-shots ./build/tests/eq1_plugin_tests "[.screens]"
```

- Run headless with `env -u DISPLAY` (xvfb crashes). Focus and accessibility cases fail headless; only macOS CI decides those. First build is about 8 to 15 minutes.
- Screenshots for a PR go in project files under `eq1/screenshots/<branch>/`, listed in the PR body. Pat wants them for every UI change.
- Build only `eq1_render eq1_cpu_budget eq1_engine_tests eq1_plugin_tests` (the CLAP `.so` fails to link on Linux, unrelated).
- The whole plugin-test binary segfaults headless, and the screens set segfaults on "Slope list snapshot": run cases one at a time (`--list-tests --verbosity quiet`, escape `,` and `[`). Dynamics screenshots vary run to run (analyzer noise).
- Null check without check.sh: `eq1_render render <dir>` in both trees, then `eq1_render compare <cur> <ref>`. CPU: `eq1_cpu_budget scenes` / `run <i> 48000 1`, alternate ref and branch 7 rounds.

## Conventions

- pluginval picks a new random seed each run; replay one with `--random-seed 0x...` (not `--seed`, which is ignored). A one-off Windows "Fuzz parameters" death is usually a flake: rerun the seed.
- Values on screen come from plugkit's `ValueText`; host parameter text must read back as itself (`ParameterTable`'s `textRoundTripFailures`).
- `check.sh docs` fails on code citing a closed ticket or one the PR closes, and on a non-ASCII `TEST_CASE` title.
- GitHub rejects review requests to Pat (PRs are authored under Pat's account); set Pat as assignee instead.
- UI rules (Pat): eq1 is the reference look; pair a centre value with a ring value where it fits; toggles like Sync or Auto are icons above their knob; main panel shows the most impactful controls, rarely changed ones go in the footer or Advanced; extend plugkit components with opt-in setters rather than change what works.
