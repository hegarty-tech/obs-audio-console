#pragma once

#include "ConsoleMidi.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <utility>

/* Keeps controller button lights in step with the console: each mapped button is sent its own
 * message back, 127 for on and 0 for off. */
class ConsoleMidiFeedback {
public:
	using Send = std::function<void(const ConsoleMidiBinding &, const std::array<uint8_t, 3> &)>;

	ConsoleMidiFeedback(const std::vector<ConsoleMidiBinding> &bindings, Send send);

	void setState(const QString &sourceUuid, ConsoleMidiTarget target, bool on, int64_t nowMs);
	void clear(const QString &sourceUuid); // light off, e.g. the track is gone
	void clearAll();

	void resend(const ConsoleMidiBinding &binding, int64_t nowMs);
	void resendAll(int64_t nowMs);
	void turnOff(const ConsoleMidiBinding &binding); // the button is no longer mapped

	/* True if a message only repeats what was just sent, as controllers with MIDI thru do. Acting on
	 * it would flip the button again, endlessly. */
	bool isEcho(MidiMessageType type, int channel, int number, bool on, int64_t nowMs);

private:
	struct Sent {
		bool on = false;
		int64_t atMs = 0;
	};
	void send(const ConsoleMidiBinding &binding, bool on);

	const std::vector<ConsoleMidiBinding> &m_bindings;
	Send m_send;
	std::map<std::pair<QString, ConsoleMidiTarget>, bool> m_states;
	std::map<std::array<int, 3>, Sent> m_sent;
};
