#pragma once

#include "ConsoleMidi.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <set>

struct ConsoleMidiEvent {
	MidiMessageType type = MidiMessageType::ControlChange;
	int channel = 0;
	int number = 0;
	float value = 0.0f; // 0..1
	bool press = false;
};

/* Reads the control changes, notes and pitch bends in one MIDI packet, skipping everything else.
 * A released note is reported as NoteOn with value 0. */
void consoleParseMidi(const uint8_t *data, size_t length, const std::function<void(const ConsoleMidiEvent &)> &emitEvent);

/* Device names handed to CoreMIDI, whose thread may read one while devices are being reconnected.
 * A returned name is never changed, moved or freed while this object lives. */
class ConsoleMidiSourceNames {
public:
	const QString *intern(const QString &name) { return &*m_names.insert(name).first; }

private:
	std::set<QString> m_names;
};
