<p align="left">
  <a href="https://hegarty.tech">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="docs/images/hegarty-logo-dark.png">
      <source media="(prefers-color-scheme: light)" srcset="docs/images/hegarty-logo-light.png">
      <img src="docs/images/hegarty-logo-dark.png" alt="hegarty.tech" height="36">
    </picture>
  </a>
</p>

# OBS Audio Console & Audio Unit Suite

A DAW-style audio mixer dock and native macOS Audio Unit (AUv2/AUv3) filter for **OBS Studio 33+**.

![OBS Audio Console in OBS Studio](docs/images/obs-33-live.png)

## What's Included

- **Audio Console (`obs-audio-console.plugin`)** — Adds a hardware-inspired mixing console dock with faders, pan knobs, stereo meters, plugin insert slots, track colors, drag-and-drop ordering, and MIDI controller support.
- **Audio Unit Filter (`mac-audiounit.plugin`)** — Lets you load native macOS AUv2 and AUv3 audio effect plug-ins on any OBS audio source.

---

## Installation

### macOS Installer (Recommended)
1. Download **`OBS-Audio-Console-*-macOS-Universal.pkg`** from [Releases](https://github.com/hegarty-tech/obs-audio-console/releases) and double-click to install.
2. Restart **OBS Studio** (version 33.0 or newer).
3. Open **Docks → Audio Console**. *(Optional: hide OBS's built-in Audio Mixer dock.)*

### Manual Install (ZIP)
1. Unzip the release archive and copy `obs-audio-console.plugin` and `mac-audiounit.plugin` into:
   ```text
   ~/Library/Application Support/obs-studio/plugins/
   ```
2. Restart **OBS Studio** and open **Docks → Audio Console**.

---

## How to Use

### Mixing & Metering
- **Faders:** Drag vertically to adjust volume. Hold **Shift** for fine adjustments, or **double-click** to reset to `0.0 dB`.
- **Input:** Click the input slot at the top of a channel strip to choose its audio device, then a single input, a stereo pair, or **All channels**. You can also right-click a track → **Input**. OBS passes at most 8 channels in **All channels** mode, so pick inputs 9 and up individually. Cameras and other sources without an audio device list show their type instead.
- **Pan:** Drag the **PAN** knob vertically to balance Left/Right. Hold **Shift** for fine control, or **double-click** to return to Center (`C`).
- **Mute / Solo / Monitor:** Click **M** to mute, **S** to solo one or more tracks, and **MON** to toggle audio monitoring.
- **Peak / Clip Reset:** Click the numeric peak readout at the top of any meter to clear `CLIP` and reset the peak hold.
- **Main Out:** The pinned strip on the far right meters your main mix (Track 1) and controls its overall level and balance. Moving the Main fader or pan leaves every input's fader, pan and meter where you set them, and Main's position is remembered between sessions. **MUTE ALL** silences the whole mix at once. OBS has no master volume, so its own Audio Mixer shows each source with Main's change included; return Main to `0.0 dB` and center before removing the plugin.

### Multi-Track Bus Strips & Sends (OBS Tracks 1–6)
- **Per-Channel `SEND ▾` Button:** Click **`SEND ▾`** on any channel strip to open a color-mapped popup for OBS Audio Tracks 1–6 and toggle which mixes that source feeds (Stream, Twitch VOD, or multi-track recording stems). The six mini colored dashes on the button show active sends at a glance.
- **Bus Strips (Tracks 2–6):** Open the **gear icon → Bus Tracks (2–6)** to add dedicated meter strips for any of OBS Tracks 2–6 to the left of **Main Out** (`Track 6 … Track 2 | Main Out`). Each bus strip includes:
  - Live stereo metering and peak dB readout for that OBS track
  - Independent **MUTE** button (mutes that bus without affecting Track 1 / Main)
  - Clickable **`N SRC ▾`** menu to assign or remove audio sources on that track
  - Custom name and color (synced with **OBS Settings → Output → Audio** track names)
- **Live Track & Channel Info on Hover:** Hover over any **bus track** name/badge (on **Main Out**, **Tracks 2–6**, or inside the **`SEND ▾`** popup) to see its OBS Output assignments (**Stream / VOD / Recording**), bitrate, sample rate, channel layout, and routed sources — or hover over any **channel strip** name plate to see its input device, audio mode, sync offset, monitoring state, color-coded sends, inserts, and MIDI mappings.

![Multi-Track Bus Strips and SEND Popup](docs/images/console-bus-sends.png)

### Audio Units & Insert Slots
- **Add Effects:** Click **`+`** in any track's **INSERTS** section (or open **Filters** on the source) and choose **Audio Unit 2/3.x Plug-in** (or any VST3, VST, or built-in OBS filter).
- **Open a Plugin UI:** Click any insert slot to open the plugin's window.
- **Bypass an Effect:** **Option-click** an insert slot (or right-click → **Bypass**).
- **Compact Dock Mode:** When you resize the Audio Console dock shorter, inserts automatically collapse into a single **`FX`** button per track. Click it to view, open, bypass, or add filters from a popup.

![Full Expanded Console](docs/images/console-expanded.png)
![Compact Console with FX Popup](docs/images/console-compact-fx.png)

### Organizing Tracks
- **Track Color:** Click a track's name plate at the bottom (or right-click → **Track Color…**) to pick a preset swatch or custom color.
- **Reorder Tracks:** Drag any track left or right by its bottom name plate or strip body, or right-click → **Move Track Left / Right / Reset Track Order**.
- **Rename:** Right-click a track → **Rename…** to rename the source across OBS.
- **Disable Track:** Right-click → **Disable Track** to unroute a track from Main without deleting it (the strip greys out until you right-click → **Enable Track**).
- **Hide / Unhide Track:** Right-click → **Hide Track** to tuck a track out of the console. Open the **gear icon** in the top-right corner under **Hidden Tracks** to bring back individual tracks or **Unhide All**.

### Connecting a MIDI Controller
1. Plug in your USB MIDI controller (hot-plugging is supported—no need to restart OBS).
2. *(Optional)* Click the **gear icon** in the top-right corner to pick a specific **MIDI Device** and **MIDI Channel** (defaults to all devices and all channels).
3. **Right-click** any fader, pan knob, **M / S / MON** button, **Main Out** or **Bus Track Mute** button, or **insert slot** and choose **MIDI Learn…**.
4. Move the fader/knob or press the button on your MIDI controller to link it.

**Button lights:** a mapped **M / S / MON**, **Main Out** or **Bus Track Mute** button gets its own message sent back (127 = on, 0 = off), so the light on the controller follows the console even when you click with the mouse. This works with any controller whose buttons light up from their own CC or note message; some need their own lighting commands and stay unlit, though their buttons still work. Set buttons to **Momentary**, not Toggle: the console does the toggling, and a Toggle button needs two presses each time.

Supports standard MIDI CC (faders, knobs, buttons), 14-bit Pitch Bend (high-resolution DAW faders), and Note On (pads/buttons). Right-click any mapped control to clear its binding, or use **Clear All** in the gear menu.

### Customizing the Console
Click the **gear icon** in the top-right corner to adjust:
- **Strip Width:** Standard or Compact
- **Meter Style:** Segmented LED or Smooth
- **Accent Color:** Blue, Amber, or Green
- **Bus Tracks (2–6):** Show or hide individual OBS Tracks 2–6 next to Main Out

---

## Building from Source (macOS)

Requires Xcode Command Line Tools and CMake 3.24+. You don't need to build OBS: the first script downloads OBS 33's headers and libraries, plus the matching Qt 6, into `.obs-sdk` (about 520 MB).

```bash
scripts/fetch-obs-sdk.sh
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
ctest --test-dir build
```

To install both plugins into your OBS plugins folder, quit OBS and run:

```bash
cmake --build build --target install-local
```

To build against your own OBS build instead of the official release, run the same script and add `-DOBS_BUILD_DIR=/path/to/obs-studio/build_macos` to the first `cmake` command.

---

## License

MIT — see [LICENSE](LICENSE).
