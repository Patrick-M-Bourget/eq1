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
