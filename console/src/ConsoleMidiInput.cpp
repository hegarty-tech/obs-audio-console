#include "ConsoleMidiInput.hpp"

void consoleParseMidi(const uint8_t *data, size_t length, const std::function<void(const ConsoleMidiEvent &)> &emitEvent)
{
	size_t i = 0; // wider than the packet length, so skipping past the end cannot wrap
	while (i < length) {
		const uint8_t status = data[i];
		if ((status & 0x80) == 0) {
			++i;
			continue;
		}
		const uint8_t message = status & 0xF0;
		const int channel = status & 0x0F;
		const bool complete = i + 2 < length;

		if (message == 0xB0 && complete) {
			const int value = data[i + 2] & 0x7F;
			emitEvent({MidiMessageType::ControlChange, channel, data[i + 1] & 0x7F,
				   static_cast<float>(value) / 127.0f, value >= 64});
			i += 3;
		} else if (message == 0x90 && complete) {
			const int velocity = data[i + 2] & 0x7F;
			// zero velocity means note off
			emitEvent({MidiMessageType::NoteOn, channel, data[i + 1] & 0x7F,
				   static_cast<float>(velocity) / 127.0f, velocity > 0});
			i += 3;
		} else if (message == 0xE0 && complete) {
			const int value = ((data[i + 2] & 0x7F) << 7) | (data[i + 1] & 0x7F);
			emitEvent({MidiMessageType::PitchBend, channel, 0, static_cast<float>(value) / 16383.0f, true});
			i += 3;
		} else if (message == 0x80 && complete) {
			emitEvent({MidiMessageType::NoteOn, channel, data[i + 1] & 0x7F, 0.0f, false});
			i += 3;
		} else if (message == 0x80 || message == 0xA0) {
			i += 3;
		} else if (message == 0xC0 || message == 0xD0) {
			i += 2;
		} else {
			++i;
		}
	}
}
