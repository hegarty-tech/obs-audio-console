# Main Fader Implementation Plan

**Goal:** Moving Main changes the sound but not the input controls.

**Architecture:** `ConsoleTrackLevel` (no Qt) owns "own level × Main" for one source. Strips read and write their own level through it; the dock hands every strip the Main level and stores it.

**Tech Stack:** C++17, Qt 6 Widgets, libobs 33.

**Spec:** docs/superpowers/specs/2026-12-22-main-fader-design.md

## Global Constraints

- Plugin only; nothing in obs-studio changes. Must load in official OBS 33.0.x.

## Review Focus

- Main to -∞ and back: every fader and level returns exactly.
- Restart or collection switch with Main down: gain applied once.
- Volume changed in OBS's own mixer while Main is down: fader follows.
- Duplicated source while Main is down: same level as the original.
- Main panned hard over: input meters and pan knobs keep reading.

### Task 1: ConsoleTrackLevel

**Files:** `console/src/ConsoleTrackLevel.{hpp,cpp}`, `tests/test_main_fader.cpp`

- [ ] Test the combination against OBS's balance law, saving, and duplicates
- [ ] Implement `consoleUnderMain(own, main, stereo)` and the class

### Task 2: Strip, meter, dock, config

**Files:** `ConsoleChannelStrip`, `ConsoleWidgets` (meter), `ConsoleDock`, `ConsoleConfig`, `README.md`

- [ ] Test the real dock off-screen: faders, pan, meters, new source, reload
- [ ] Strip fader converts only (detached from the source); volume and balance signals feed `ConsoleTrackLevel`
- [ ] Dock keeps the Main level, restores it, saves it after movement stops
- [ ] Update README
