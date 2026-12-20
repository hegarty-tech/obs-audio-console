# OBS Audio Console & Audio Unit Suite

A pair of standalone **OBS Studio 33+** plugins for macOS that bring a DAW-inspired mixing console (with CoreMIDI Learn) and native **AUv2 / AUv3 Audio Unit** hosting to OBS—packaged and released together.

![OBS Audio Console running live in OBS Studio 33.0.3](docs/images/obs-33-live.png)

---

## Screenshots

### Full Expanded Console (Inserts Rack + Pan + Sculpted Faders + LED Meters + Main Out)

![Full Expanded Audio Console](docs/images/console-expanded.png)

### Compact Dock Mode (Collapsed `FX` Inserts Popup)

![Compact Audio Console with Collapsed FX Popup](docs/images/console-compact-fx.png)

---

## Included Plugins

| Plugin Bundle | What It Adds |
|---|---|
| **`obs-audio-console.plugin`** | A standalone **Audio Console** dock (**Docks → Audio Console**) featuring DAW channel strips, insert slots, VCA Master bus, track colors, drag-and-drop track ordering, and native macOS CoreMIDI Learn. |
| **`mac-audiounit.plugin`** | An **Audio Unit 2/3.x Plug-in** audio filter that hosts native macOS AUv2 and AUv3 effect plug-ins (including out-of-process AUv3 units and sidechain-capable effects). |

Both plugins target the **OBS 33.0.0 ABI** using only public `libobs` and `obs-frontend-api` symbols, so they load cleanly on official **OBS 33.0.x** and **33.1.x+** releases without requiring a custom OBS build.

---

## Features

### Audio Console (`obs-audio-console.plugin`)

#### Channel Strips & Metering
- **Sculpted Console Fader:** Vertical beveled fader cap with recessed track, unity (`0 dB`) hairline, and engraved logarithmic dB scale (`0`, `5`, `10`, `20`, `40`, `∞`).
- **Compact Stereo Pan / Balance Knob:** Rotary metallic dial with glowing accent arc and stacked `PAN` + `L`/`C`/`R` readout wired directly to OBS source balance.
- **Stereo LED / Smooth Meters:** Recessed dual-channel meter well with peak-hold ticks, switchable **Segmented LED** or **Smooth Gradient** rendering, and a clickable top peak/clip indicator (`CLIP` / max dB).
- **Hardware-Style Buttons:** Illuminated `M` (Mute), `S` (Solo), and `MON` (Audio Monitoring) buttons built on `QAbstractButton` so third-party OBS themes cannot distort them.
- **Non-Destructive Solo:** Soloing one or more strips mutes all other sources and restores every source's original mute state when the last solo is cleared.

#### DAW Inserts Rack & Adaptive Dock Height
- **Direct Plugin Access:** Every audio filter on a source appears in order as a clickable insert slot with an active/bypass LED dot. Clicking opens the plugin's native editor window (**AUv2/AUv3**, **VST3**, or **VST 2.x**) or the OBS Filters dialog for built-in filters.
- **Adaptive Height:** Drag the Audio Console dock down to ~230px tall—below `400px`, the inserts rack automatically collapses into a single compact **`[ • FX active/total ▾ ]`** pill button per strip that opens a floating inserts popup; below `285px`, minor scale ticks and category subtitles automatically hide to preserve fader travel.
- **Aligned Strips:** In expanded mode, all strips pad to the same insert row count so fader bays and meters stay horizontally aligned.

#### Main Out (VCA Master)
- **Pinned Right-Hand Master Strip:** Always visible on the right edge of the console while channel strips scroll horizontally.
- **Live Track 1 Metering:** Taps OBS Track 1 directly (`audio_output_connect`) for real-time stereo peak metering and clip detection.
- **VCA Master Fader & Balance:** Rides all active source volumes proportionally when pulled away from unity (`0.0 dB`) and restores original relative levels when returned to `0.0 dB`.
- **Mute All:** One-click master mute that snapshots and restores every source's prior mute state.

#### Track Organization & State
- **Track Colors:** Click any strip's bottom scribble strip (or right-click → **Track Color…**) to choose from **12 studio console swatches** or any custom color via the native macOS color picker. Saved per source.
- **Drag-and-Drop Reordering:** Grab any strip by its scribble strip or empty strip body and drag left/right—an elevated, shadowed snapshot of the whole strip glides smoothly under the cursor while neighboring strips part live. Also available via right-click → **Move Track Left / Right / Reset Track Order**.
- **Rename Anywhere:** Right-click → **Rename…** renames the underlying OBS source everywhere (Sources list, Filters, built-in mixer, and Audio Console).
- **Disable / Enable Track:** Right-click → **Disable Track (Unroute from Main)** saves the source's track routing mask and sets `audio_mixers` to `0` so no audio routes to Main. Disabled strips grey out (42% opacity, `DISABLED` label, greyed meter/color bar) and lock all buttons, fader, pan, inserts, and MIDI input until re-enabled.
- **Hide / Unhide Track:** Right-click → **Hide Track** hides the strip (synced with OBS's `mixer_hidden` flag). Open the **gear icon** popup → **HIDDEN TRACKS** to unhide individual tracks by name or click **Unhide All**.

#### CoreMIDI & MIDI Learn
- **Zero-Dependency Native macOS CoreMIDI:** Automatically connects all macOS MIDI inputs and handles USB MIDI hot-plugging without restarting OBS.
- **Supported MIDI Messages:**
  - **7-bit Control Change (`CC`)** — faders, rotary encoders/knobs, and CC buttons.
  - **14-bit Pitch Bend** — high-resolution motorized/DAW faders (e.g., Mackie Control / MCU surfaces).
  - **Note On** — pads and buttons for Mute, Solo, Monitor, Main Mute All, Open Plugin UI, and Bypass Plugin.
- **Right-Click MIDI Learn:** Right-click any **Fader**, **Pan knob**, **`M` / `S` / `MON`**, **Main Out control**, or **Insert slot** (Open Plugin UI / Bypass) → **MIDI Learn…**. The control highlights with a gold border; move a control or press a pad on your MIDI hardware to bind it immediately.
- **Device & Channel Filtering:** Open the top-right **gear icon** popup to filter by **All MIDI Devices** or a specific controller, filter by **All MIDI Channels** or **MIDI Channel 1–16**, view mapping count, or **Clear All** mappings.

#### Console Customization & Floating Dock Behavior
- **Top-Right Gear Popup** (no wasted title bar):
  - **Strip Width:** `Standard` (92px) or `Compact` (78px)
  - **Meter Style:** `LED` (segmented) or `Smooth` (gradient)
  - **Accent Color:** `Blue`, `Amber`, or `Green`
- **Floating Dock Z-Order (macOS):** When detached as a floating dock, the Audio Console automatically lowers its macOS window level to `NSNormalWindowLevel` so AU, VST3, VST2, and OBS Filter windows naturally remain on top while you mix.

---

### Audio Unit Filter (`mac-audiounit.plugin`)

- Hosts native macOS **AUv2** and **AUv3** audio effect plug-ins directly on any OBS audio source.
- Runs out-of-process Audio Units cleanly and reports plugin latency.
- Opens native plugin GUIs above floating OBS docks (`NSFloatingWindowLevel + 1`, `hidesOnDeactivate = YES`) so switching away from OBS hides plugin windows cleanly.
- Exposes its `au_editor` property button so `obs-audio-console.plugin` can open and MIDI-learn AU editors directly from channel insert slots.

---

## Controls & Shortcuts Cheatsheet

| Action | Gesture |
|---|---|
| Fine fader / pan adjustment | Hold **Shift** while dragging |
| Reset fader to `0.0 dB` | **Double-click** fader |
| Reset pan to Center (`C`) | **Double-click** pan knob |
| Reset meter peak / `CLIP` LED | **Click** top peak readout on meter |
| Open insert plugin UI | **Click** insert slot (or click inside collapsed `FX` popup) |
| Toggle insert bypass | **Option-click** insert slot |
| Pick track color | **Click** bottom scribble strip (or right-click → **Track Color…**) |
| Reorder channel strips | **Drag left/right** on scribble strip or empty strip body |
| MIDI Learn any control | **Right-click** fader, pan, `M`/`S`/`MON`, Main Out, or insert slot |
| Console / MIDI / Hidden settings | **Click** top-right gear icon |

---

## Installation

### From Release / Pre-built Bundles

1. Download or build `obs-audio-console.plugin` and `mac-audiounit.plugin`.
2. Copy both `.plugin` bundles into your OBS Studio user plugins folder:
   ```text
   ~/Library/Application Support/obs-studio/plugins/
   ```
3. Restart **OBS Studio** (33.0+ required).
4. Open **Docks → Audio Console** (you can optionally hide OBS's built-in Audio Mixer dock).
5. To add an Audio Unit effect, open **Filters** on any audio source (or click **`+`** in the Audio Console inserts rack) and choose **Audio Unit 2/3.x Plug-in**.

---

## Building from Source (macOS)

### Prerequisites
- macOS with Xcode Command Line Tools
- CMake 3.24+
- A local OBS Studio 33.x build tree (for `libobs.framework`, `obs-frontend-api.dylib`, `obs-deps`, and OBS's Qt6 framework)

### Configure & Build Both Plugins

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DOBS_SOURCE_DIR=/path/to/obs-studio \
  -DOBS_BUILD_DIR=/path/to/obs-studio/build_macos \
  -DOBS_DEPS_DIR=/path/to/obs-studio/.deps/obs-deps-2026-10-23-universal \
  -DOBS_QT6_DIR=/path/to/obs-studio/.deps/obs-deps-qt6-2026-10-23-universal

cmake --build build -j
```

Optional: sign with a Developer ID instead of ad-hoc signing (`-`):

```bash
cmake -B build -DCODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)"
```

### Install Locally to OBS

```bash
cmake --build build --target install-local
```

This copies both `build/console/obs-audio-console.plugin` and `build/audiounit/mac-audiounit.plugin` into `~/Library/Application Support/obs-studio/plugins/`.

---

## Repository Layout

```text
obs-audio-console/
├── CMakeLists.txt                  # Top-level build + install-local target
├── LICENSE                         # MIT License
├── README.md
├── console/                        # obs-audio-console.plugin
│   ├── CMakeLists.txt
│   ├── data/locale/en-US.ini
│   └── src/
│       ├── plugin-main.cpp         # Module entry point & dock registration
│       ├── ConsoleDock.{hpp,cpp}   # Main dock, drag-reorder, Solo, VCA Master, Hide/Unhide
│       ├── ConsoleChannelStrip.*   # Per-source strip, Disable Track, Rename, MIDI wiring
│       ├── ConsoleWidgets.*        # Fader, Pan Knob, Meter, Buttons, Scribble, Main Strip, Gear Popup
│       ├── ConsoleInserts.*        # Expanded inserts rack & collapsed FX popup
│       ├── ConsoleMidi.*           # Native CoreMIDI manager & MIDI Learn engine
│       ├── ConsoleConfig.*         # Standalone JSON config persistence
│       ├── ConsoleTheme.hpp        # Studio color palette & console options
│       └── macos-window-level.mm   # Floating dock NSNormalWindowLevel helper
└── audiounit/                      # mac-audiounit.plugin
    ├── CMakeLists.txt
    ├── data/locale/en-US.ini
    └── src/
        ├── AUPlugin.h
        ├── AUPlugin.mm             # AUv2/AUv3 audio processing & native editor window
        └── audio-unit-filter.mm    # OBS audio filter registration & properties
```

---

## Configuration & Persistence

- **Plugin Settings, Track Order, and MIDI Mappings:**
  ```text
  ~/Library/Application Support/obs-studio/plugin_config/obs-audio-console/config.json
  ```
- **Per-Source Settings** (stored in OBS's scene collection private source settings):
  - `console_color` — hex color (`#rrggbb`) for the strip's scribble bar
  - `console_prev_mixers` — saved track routing mask when a track is disabled
  - `mixer_hidden` — shared with OBS's built-in mixer hide state

---

## License

MIT License — see [LICENSE](LICENSE) for details.
