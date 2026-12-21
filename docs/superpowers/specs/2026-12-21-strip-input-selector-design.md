# Channel strip input selector

Status: approved 2026-12-21

## Intent

Change what feeds a console channel (device, and which input on that device)
from the strip itself, without opening OBS's Properties dialog.

## Goals

- See each channel's current input at a glance.
- Pick a device and a mono input or stereo pair in one menu.
- Stay interchangeable with Properties: same settings, either can edit them.

Non-goals: adding or removing sources, sample rate or buffer settings, per-app
capture, changes to OBS itself.

Must not: switch a camera's video, silently fall back to another device, or
lose a channel map the user set in Properties.

## Approaches

1. Input slot at the top of the strip: always visible, costs about 20px.
2. "Input" submenu in the strip's right-click menu: no space, but hidden.
3. Both, sharing one menu builder. **Proposed.** The submenu covers
   the ultra-short layout, where the slot is hidden.

Scope decided by the user: device *and* channel, not device only.

## What you see

    +------------------+
    | Quantum… · 3   v |   mono input 3
    |     INSERTS      |

    v Quantum 2626      >   All channels (OBS mix)
      Only Mic SM7B     >   ---------------
      AUDIO4c           >   1  Mic/Line 1
      Default           >   2  Mic/Line 2
                          v 3  Mic/Line 3
                            ...
                            ---------------
                            Stereo pair     >  1-2, 3-4, 5-6 ...

- The device name is shortened first; the channel suffix always stays visible.
- Suffix: none for the OBS mix, `3` for mono, `3-4` for a pair, `custom` for
  any other map made in Properties.
- A device with one input has no submenu; clicking it selects the device.
- Selected device missing: the slot shows its last known name in amber.
  It stays selected, and OBS keeps retrying it.
- Input names come from the device; unnamed inputs read "Input N".

## Behaviour

- Editable: audio-only sources with a `device_id` list property. Channel choice
  is offered for `coreaudio_input_capture` only; other types get device only.
- Read-only: everything else, including cameras (changing their device would
  change the picture), clones and screen capture. The slot shows the type, dimmed.
- While streaming or recording, a change asks for confirmation, because OBS
  restarts the capture and the audio drops out briefly.
- The slot follows changes made in Properties through the source's `update`
  signal, handed to the UI thread like the strip's other signals.
- Device lists are read when the menu opens, so newly connected devices appear.

## How OBS stores it

Read from `plugins/mac-capture/mac-audio.c`:

| Choice | `enable_downmix` | `output-<device>-1` | `output-<device>-2` |
|---|---|---|---|
| All channels | true | untouched | untouched |
| Mono input 3 | false | 3 | 3 |
| Pair 3-4 | false | 3 | 4 |

- `<device>` is the device id put through OBS's own cleanup (last 64
  characters; letters and digits kept; `-`, space, `_`, `:` become `_`; the rest
  dropped). The plugin must copy this exactly or OBS ignores the map.
- Mono goes to both sides so it sits in the centre. If OBS runs in mono, only
  key 1 is written. In surround, outputs above 2 are set to -1 (silent).
- The device and map are written in a single `obs_source_update`, giving one
  restart. Maps for other devices stay in the settings.
- Choosing "All channels" keeps the old map but turns it off.

Limit worth knowing: OBS passes at most 8 channels through in "All channels"
mode, so inputs 9 and up on a large interface are only reachable by picking them.

OBS only names channels for the device a source is already using, so the plugin
asks CoreAudio directly for other devices' input counts and names.

## Parts

- `ConsoleInputRouting`: reads and writes the settings above. No UI.
- `ConsoleAudioDevices` (macOS): input counts and names from CoreAudio.
- `ConsoleInputSlot`: the widget. Its menu builder also fills the submenu.
- `ConsoleChannelStrip`: hosts both; its hover card reuses the same lookup.

## Checks

- Unit tests (the repo has none yet, so this adds a small test target) for the
  id cleanup, map writing in mono/stereo/surround, and reading maps back.
- By hand in OBS: switch device and channel, confirm Properties agrees, unplug
  the device, change while recording, restart OBS and confirm it persists.

## Left to the builder

Exact slot height, colours and font, following the existing strip styling.
