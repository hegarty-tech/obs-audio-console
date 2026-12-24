# Main fader that leaves the inputs alone

Status: approved 2026-12-22

## Intent

Moving Main should feel like a mixing console: the mix gets quieter or shifts
sideways while every input control stays where it was put.

## Goals

- Input faders, dB readouts, pan knobs and meters show the track's own setting.
- What OBS hears stays the same as before: own setting combined with Main.
- Main and the track settings survive a restart and scene collection changes.
- A source added while Main is down follows Main.
- MUTE ALL is unchanged; it still lights every M button.

Non-goals: changing OBS, or stopping OBS's own Audio Mixer sliders from moving.

Must not: lose a fader position when Main is at -∞, or pull Main's gain in twice.

## Approaches

1. Keep both numbers, send OBS the combination. **Picked.** Plugin only, exact.
   OBS's own mixer shows the combined value.
2. A gain filter on every source: OBS's sliders stay still, but every source in
   the user's scenes gains a filter.
3. Edit the final mix in an audio callback: unsupported, outputs could miss it.

## How it works

- `ConsoleTrackLevel` holds a track's own level and the current Main level, and
  writes the combination to the source. Two OBS stereo balances in series equal
  one balance plus a volume change, so the result is exact.
- While Main is off 0 dB / centre, own and combined levels are kept in the
  source's private settings, saved with the scene collection. The own level is
  trusted only if the combined one still matches the source.
- A volume set elsewhere (OBS mixer, websocket) is what the user wants to hear:
  own level = that volume with Main taken back out.
- Main's position is stored in the plugin's config.
- Tracks are not touched while a scene collection is loading.
