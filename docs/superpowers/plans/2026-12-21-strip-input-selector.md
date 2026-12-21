# Channel Strip Input Selector Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Pick a channel's input device, and the mono input or stereo pair on it, from the console strip.

**Architecture:** A Qt-free routing module translates between a channel choice and OBS's CoreAudio source settings. A source layer reads and applies that state on an `obs_source_t`, and a CoreAudio module supplies input names and hot-plug events. One menu builder feeds both the new slot widget and the strip's right-click submenu.

**Tech Stack:** C++17, Qt 6 Widgets, libobs, CoreAudio, CMake/CTest. The bundled Qt has no QtTest, so tests are plain executables.

**Spec:** `docs/superpowers/specs/2026-12-21-strip-input-selector-design.md`

## Global Constraints

- All changes are in `obs-audio-console`; nothing in `obs-studio` changes.
- Editable: audio-only sources with a string-list `device_id` property. Channel choice only for `coreaudio_input_capture`.
- Device and map are written in a single `obs_source_update`.
- A missing device stays selected; never fall back to another.
- Never write settings when the choice equals the current state.
- Channel numbers are 1-based in settings and UI. At most 64 inputs are listed (`MAX_DEVICE_INPUT_CHANNELS`).
- Work on branch `input-selector`. Paths below are relative to the repo root.
- Follow the repo's style: tabs, `m_` members, `tr()` for UI text.

## Review Focus

- **Source deleted while the menu or confirm dialog is open:** nothing is applied, no crash. (Task 5, manual)
- **Device unplugged while its menu is open:** the choice is saved and the slot turns amber. (Task 2 `applies_missing_device`)
- **Two devices with the same name:** selection and tick follow the id, not the name. (Task 2 `same_name_devices_use_id`)
- **Saved input number beyond what the device now has:** the slot still shows that number; opening the menu changes nothing. (Task 1 `reads_out_of_range`)
- **Loopback devices that report blank input names:** entries read "Input 1", "Input 2". (Task 1 `input_label`)

## Files

| File | Responsibility |
|---|---|
| `console/src/ConsoleInputRouting.{hpp,cpp}` | Settings keys and channel maps. No Qt, no sources. |
| `console/src/ConsoleInputSource.{hpp,cpp}` | Read state from, and apply it to, an OBS source. |
| `console/src/ConsoleAudioDevices.{hpp,cpp}` | CoreAudio input names, device-change signal. |
| `console/src/ConsoleInputSlot.{hpp,cpp}` | Slot widget and shared menu builder. |
| `console/src/ConsoleChannelStrip.{hpp,cpp}` | Hosts the slot, submenu and hover text. |
| `tests/` | `test_input_routing.cpp`, `test_input_source.cpp`, `CMakeLists.txt` |

`ConsoleInputSource` is an addition to the spec's list of parts: it keeps source handling out of the settings module so both can be tested.

---

### Task 1: Channel routing settings

**Files:** Create `console/src/ConsoleInputRouting.{hpp,cpp}`, `tests/CMakeLists.txt`, `tests/test_input_routing.cpp`. Modify `CMakeLists.txt`, `console/CMakeLists.txt`.

**Interfaces (produces):**

```cpp
namespace ConsoleInputRouting {
enum class Mode { All, Mono, Pair, Custom };
struct Channels { Mode mode = Mode::All; int first = 0; };  // first: 1-based, 0 for All/Custom
bool operator==(const Channels &a, const Channels &b);
std::string sanitizeDeviceId(const std::string &deviceId);
std::string channelKey(const std::string &deviceId, int output);          // output is 1-based
Channels readChannels(obs_data_t *settings, const std::string &deviceId, int obsChannels);
// nullopt channels: write device_id only
OBSDataAutoRelease buildUpdate(const std::string &deviceId, const std::optional<Channels> &channels, int obsChannels);
std::string channelSuffix(const Channels &c);
std::string inputLabel(int number, const std::string &rawName);
}
```

- [ ] **Step 1: Add the test target.** In the root `CMakeLists.txt`, call `enable_testing()` and `add_subdirectory(tests)` after `console`. `tests/CMakeLists.txt` builds `test_input_routing` from its test file and `ConsoleInputRouting.cpp`, with the console target's include paths, linking `${LIBOBS_FRAMEWORK}`. Set `BUILD_RPATH` to `${OBS_BUILD_DIR}/libobs/RelWithDebInfo;${OBS_DEPS_DIR}/lib` and register it with `add_test`. Add the new sources to `console/CMakeLists.txt`.

- [ ] **Step 2: Write the failing tests.** Use a `CHECK(expr)` macro that prints file, line and expression, and makes `main` return 1. Do not use `assert`; RelWithDebInfo compiles it out.

```cpp
// sanitize
CHECK(sanitizeDeviceId("com.rogueamoeba.Loopback:01234567-89AB") == "comrogueamoebaLoopback_01234567_89AB");
CHECK(sanitizeDeviceId("a b_c-d:e,f") == "a_b_c_d_ef");
CHECK(sanitizeDeviceId(std::string(10, 'x') + std::string(64, 'y')) == std::string(64, 'y'));
CHECK(channelKey("AB1C23456789", 2) == "output-AB1C23456789-2");

// buildUpdate, key(n) = channelKey("dev", n)
// stereo Mono 3:   enable_downmix false, key1=3, key2=3
// stereo Pair 3:   enable_downmix false, key1=3, key2=4
// OBS mono Mono 3: key1=3, no user value for key2
// 5.1 Mono 3:      key1=3, key2=3, key3..key6=-1
// All:             enable_downmix true, no user value for key1 or key2
// nullopt:         only device_id has a user value
// every case:      device_id == "dev"

// readChannels, stereo unless noted
// downmix true, keys 3/3     -> All
// downmix false, keys 3/3    -> Mono 3
// downmix false, keys 3/4    -> Pair 3
// downmix false, keys 2/3    -> Custom   (pairs start on odd inputs)
// downmix false, keys 4/3    -> Custom
// downmix false, no keys     -> Custom
// OBS mono, key1=3           -> Mono 3
// 5.1, keys 3/3, key3=5      -> Custom
// reads_out_of_range: 99/99  -> Mono 99

// channelSuffix: All "", Mono 3 "3", Pair 3 "3-4", Custom "custom"
// input_label: (2,"") "Input 2"; (1,"1") "Input 1"; (3,"Line In 3") "Line In 3"
```

  Turn each comment line into `CHECK`s with those values. Set `enable_downmix` explicitly in every read test; a bare `obs_data_t` lacks the source's default of true.

- [ ] **Step 3: Run and see it fail.**
  Run: `cmake -S . -B build && cmake --build build --target test_input_routing`
  Expected: link or compile error for the missing functions.

- [ ] **Step 4: Implement the module.** `sanitizeDeviceId` mirrors `sanitize_device_name` in `obs-studio/plugins/mac-capture/mac-audio.c`: take the last 64 bytes, keep ASCII letters and digits, turn `-`, space, `_` and `:` into `_`, drop the rest. In `readChannels`, a key that is absent or not positive means silent, and outputs 3 and up must all be silent for Mono or Pair.

- [ ] **Step 5: Run and see it pass.**
  Run: `cmake --build build --target test_input_routing && ctest --test-dir build --output-on-failure`
  Expected: `100% tests passed`.

- [ ] **Step 6: Commit** as `console: Add input channel routing settings`.

### Task 2: Read and apply a source's input

**Files:** Create `console/src/ConsoleInputSource.{hpp,cpp}`, `tests/test_input_source.cpp`. Modify both `CMakeLists.txt` source lists.

**Interfaces:**
- Consumes: everything in `ConsoleInputRouting`.
- Produces:

```cpp
struct ConsoleInputDevice { QString id; QString name; };
struct ConsoleInputState {
	bool editable = false;
	bool channelsEditable = false;
	bool missing = false;
	QString deviceId;
	QString name;       // device name, or the source type's display name when not editable
	ConsoleInputRouting::Channels channels;
};
QList<ConsoleInputDevice> consoleInputDevices(obs_source_t *source);
ConsoleInputState consoleInputState(obs_source_t *source);
// false when nothing changed or the source is not editable
bool consoleApplyInput(obs_source_t *source, const QString &deviceId, const ConsoleInputRouting::Channels &channels);
```

- [ ] **Step 1: Write the failing tests.** Start with `obs_startup("en-US", nullptr, nullptr)` and end with `obs_shutdown()`. Register fake sources whose `update` callback increments a counter, each with a `device_id` list of `("Dev A","a")`, `("Twin","t1")`, `("Twin","t2")`:
  - `coreaudio_input_capture`, `OBS_SOURCE_AUDIO`, with `enable_downmix` defaulting to true
  - `fake_other`, `OBS_SOURCE_AUDIO`
  - `fake_camera`, `OBS_SOURCE_AUDIO | OBS_SOURCE_ASYNC_VIDEO`
  - `fake_plain`, `OBS_SOURCE_AUDIO`, with no properties

  obs_startup needs no video or audio setup here. Shutdown prints `gs_texture_destroy` debug lines, which are harmless.

```cpp
// applies_once:        Mono 3 on "a" -> true, counter +1; state is "a", "Dev A", Mono 3
// skips_same_choice:   repeat it    -> false, counter unchanged
// same_name_devices_use_id: apply "t2" -> state.deviceId == "t2", name "Twin"
// applies_missing_device:   apply "gone" -> true; state.missing, deviceId "gone"
// remembers_name:      on "a", read state, then drop "Dev A" from the list
//                      -> state.missing, name still "Dev A"
// default_not_missing: deviceId "default", absent from list -> !missing
// other_type:          editable, !channelsEditable; apply writes no enable_downmix user value
// camera:              !editable; apply -> false, counter unchanged
// plain:               !editable; name is the type's display name
```

- [ ] **Step 2: Run and see it fail.** Build target `test_input_source` (link `Qt6::Core`, add the Qt lib directory to its rpath). Expected: missing functions.

- [ ] **Step 3: Implement.** Decisions the tests leave open:
  - Editable means the output flags include `OBS_SOURCE_AUDIO`, exclude `OBS_SOURCE_VIDEO`, and `device_id` is an `OBS_PROPERTY_LIST` of format string.
  - Channels are editable when `obs_source_get_unversioned_id` is `coreaudio_input_capture`.
  - The output count comes from `obs_get_audio_info` and `get_audio_channels`; use 2 when audio is not set up.
  - When the device is found, save its name in the source's private settings as `console_input_name` with `console_input_id`. Use the saved name only if the id matches; otherwise show the id. Read private settings the way `console_color` is read.

- [ ] **Step 4: Run and see it pass.** Run: `cmake --build build && ctest --test-dir build --output-on-failure`. Expected: 2 tests pass.

- [ ] **Step 5: Commit** as `console: Read and apply a source's input device`.

### Task 3: Input names and hot-plug events from macOS

**Files:** Create `console/src/ConsoleAudioDevices.{hpp,cpp}`. Modify `console/CMakeLists.txt` (link `-framework CoreAudio`).

**Interfaces:**
- Consumes: `ConsoleInputRouting::inputLabel`.
- Produces:

```cpp
class ConsoleAudioDevices : public QObject {
	Q_OBJECT
public:
	static ConsoleAudioDevices *instance();        // same pattern as ConsoleMidiManager::instance()
	QStringList inputNames(const QString &uid) const; // one per input; empty if not connected
signals:
	void devicesChanged();                         // always emitted on the UI thread
};
```

- [ ] **Step 1: Implement `inputNames`.** Resolve `"default"` through `kAudioHardwarePropertyDefaultInputDevice`, and others by matching `kAudioDevicePropertyDeviceUID`. Count by summing `mNumberChannels` over `kAudioDevicePropertyStreamConfiguration` in the input scope, capped at 64. Names come from `kAudioObjectPropertyElementName` (input scope, element N), passed through `inputLabel`. Release every returned `CFStringRef`.

- [ ] **Step 2: Implement `devicesChanged`.** Listen on `kAudioObjectSystemObject` for `kAudioHardwarePropertyDevices` and `kAudioHardwarePropertyDefaultInputDevice`. The callback runs on a CoreAudio thread, so emit through a queued `invokeMethod`. Remove both listeners in the destructor. Outside `__APPLE__`, return an empty list and never emit.

- [ ] **Step 3: Check against real hardware.** Write a throwaway program in the scratch directory, not the repo, that prints `inputNames` for these ids:

| id | Expected |
|---|---|
| `AB1C23456789` (Quantum 2626) | 26 names, first `Mic/Instrument In 1`, ninth `SPDIF In 1` |
| `com.rogueamoeba.Loopback:01234567-89AB-CDEF-0123-456789ABCDEF` | `Input 1` to `Input 4` |
| `nope` | empty |

- [ ] **Step 4: Build the plugin and commit** as `console: List audio device inputs from CoreAudio`.

### Task 4: Slot widget and menu

**Files:** Create `console/src/ConsoleInputSlot.{hpp,cpp}`. Modify `console/CMakeLists.txt`.

**Interfaces:**
- Consumes: Task 2's functions, `ConsoleAudioDevices::instance()->inputNames()`, `ConsoleInputRouting::channelSuffix`.
- Produces:

```cpp
using ConsoleInputPick = std::function<void(const QString &deviceId, ConsoleInputRouting::Channels channels)>;
void consoleFillInputMenu(QMenu *menu, obs_source_t *source, const ConsoleInputPick &pick);

class ConsoleInputSlot : public QWidget {
	Q_OBJECT
public:
	explicit ConsoleInputSlot(QWidget *parent = nullptr);
	void setState(const ConsoleInputState &state);
	void setAccentColor(const QColor &color);
signals:
	void menuRequested(const QPoint &globalPos); // bottom-left of the slot; only when editable
};
```

- [ ] **Step 1: Build the menu.** One entry per device from `consoleInputDevices`, in OBS's order, ticked by id.
  - If channels are editable and the device has two or more inputs, the entry is a submenu: `All channels (OBS mix)`, separator, one entry per input as `N  <name>`, separator, then a `Stereo pair` submenu with `1-2`, `3-4` and so on. An odd last input gets no pair. The current choice is ticked on the current device only.
  - Otherwise the entry picks the device with `Mode::All`.
  - A missing current device is listed first as a ticked, disabled `<name> (not connected)`.
  - Escape `&` as `&&` in device and input names.

- [ ] **Step 2: Paint the slot.** Fixed height 20px. Same recessed look as the dB readout: background `#101216`, border `#232831`, radius 3, text `#c8d0dc`. Draw the chevron and ` · <suffix>` first, then the device name in the remaining width using `Qt::ElideRight`, so the suffix always survives at 78px strip width. Missing: text `#f59e0b`. Not editable: text `#5e6675`, no chevron. On hover, use the accent colour for the border when editable. The tooltip is the full name and suffix.

- [ ] **Step 3: Handle input.** A left press emits `menuRequested` and accepts the event, so the strip does not start a drag. Right-click goes to the strip's own menu.

- [ ] **Step 4: Build and commit** as `console: Add input slot widget and menu`. Expected: a clean build; Task 5 tests it in OBS.

### Task 5: Put it on the strip

**Files:** Modify `console/src/ConsoleChannelStrip.{hpp,cpp}`, `README.md`.

**Interfaces:**
- Consumes: Tasks 2 to 4.
- Produces: private `void refreshInput()`, `void pickInput(const QString &deviceId, ConsoleInputRouting::Channels channels)`, `static void obsUpdated(void *data, calldata_t *params)`, and member `ConsoleInputSlot *m_inputSlot`.

- [ ] **Step 1: Add the slot** as the first item in `root`, above the inserts section, with 4px side margins. Hide it in `setHeightMode` when `ultraShort`. Pass the accent through `applyOptions`.

- [ ] **Step 2: Keep it current.** `refreshInput()` calls `setState(consoleInputState(src))`. Call it at the end of the constructor, on `ConsoleAudioDevices::devicesChanged`, and from the source's `"update"` signal through `obsUpdated`, queued like `obsMutedChanged`. Do not call it from `syncFromSource`: that runs on every fader or mute change, and listing devices is too slow for it.

- [ ] **Step 3: Implement `pickInput`.** If `obs_frontend_streaming_active()` or `obs_frontend_recording_active()`, ask first with `QMessageBox::question`, defaulting to No:
  - Title: `Change Input While Live?`
  - Text: `Changing the input of "%1" will briefly interrupt its audio in your stream or recording.`

  Hold the strip in a `QPointer` across the dialog, and take the strong source reference only after it closes. Then call `consoleApplyInput`. Skip the question when the choice equals the current state.

- [ ] **Step 4: Add the submenu.** In `showStripContextMenu`, add `Input` directly after `Track Color…` using `consoleFillInputMenu`, only when the state is editable.

- [ ] **Step 5: Reuse the lookup in the hover card.** In `buildSourceTooltipHtml`, replace the `device_id` branch with `consoleInputState` for editable sources, showing `<name> · <suffix>`, plus `(not connected)` when missing. Keep the existing `device`, `local_file` and `url` handling for the rest.

- [ ] **Step 6: Build, test and install.** Ask the user to quit OBS first; installing replaces the loaded plugin.
  Run: `cmake --build build && ctest --test-dir build --output-on-failure && cmake --build build --target install-local`

- [ ] **Step 7: Check in OBS.** Note the user's current SM7B input first and restore it afterwards.

| Do | Expect |
|---|---|
| Pick Quantum 2626, input 1 | Slot ends in `· 1`; the log shows `Channel map enabled: [0,0] (26 channels available)` |
| Open Properties | Device is Quantum, downmix off, both channels `Mic/Instrument In 1` |
| Pick input 9 or higher | Log map matches; this input is unreachable in All channels |
| Change the device in Properties | The slot follows |
| Re-pick the current choice | No new `initialized` log line |
| Unplug a USB device in use, then reconnect | Amber, then normal; the selection is kept |
| Change input while recording, answer No, then Yes | No leaves it alone; Yes changes it |
| Delete a source with its menu or dialog open | No crash |
| Camera clone strip | Type shown dimmed; not clickable |
| Shrink the dock below 285px | Slot hidden; the Input submenu still works |
| Compact width, all three accents | The suffix stays visible |
| Restart OBS | The choice persists |

- [ ] **Step 8: Document and commit.** Add the input slot to the README's feature list, including the 8-channel limit of All channels. Commit as `console: Select a channel's input from the strip`.
