#include "ConsoleMidiFeedback.hpp"

namespace {
constexpr int64_t kEchoMs = 50;
}

ConsoleMidiFeedback::ConsoleMidiFeedback(const std::vector<ConsoleMidiBinding> &bindings, Send send)
	: m_bindings(bindings),
	  m_send(std::move(send))
{
}

void ConsoleMidiFeedback::setState(const QString &sourceUuid, ConsoleMidiTarget target, bool on, int64_t nowMs)
{
	const auto key = std::make_pair(sourceUuid, target);
	const auto it = m_states.find(key);
	if (it != m_states.end() && it->second == on)
		return;
	m_states[key] = on;
	for (const auto &b : m_bindings) {
		if (b.sourceUuid == sourceUuid && b.target == target)
			resend(b, nowMs);
	}
}

void ConsoleMidiFeedback::clear(const QString &sourceUuid)
{
	for (const auto &b : m_bindings) {
		if (b.sourceUuid == sourceUuid && m_states.count({b.sourceUuid, b.target}))
			turnOff(b);
	}
	for (auto it = m_states.begin(); it != m_states.end();)
		it = it->first.first == sourceUuid ? m_states.erase(it) : std::next(it);
}

void ConsoleMidiFeedback::clearAll()
{
	for (const auto &b : m_bindings) {
		if (m_states.count({b.sourceUuid, b.target}))
			turnOff(b);
	}
	m_states.clear();
}

void ConsoleMidiFeedback::resend(const ConsoleMidiBinding &binding, int64_t nowMs)
{
	const auto it = m_states.find({binding.sourceUuid, binding.target});
	if (it == m_states.end())
		return;
	m_sent[{static_cast<int>(binding.type), binding.channel, binding.number}] = {it->second, nowMs};
	send(binding, it->second);
}

void ConsoleMidiFeedback::resendAll(int64_t nowMs)
{
	for (const auto &b : m_bindings)
		resend(b, nowMs);
}

void ConsoleMidiFeedback::turnOff(const ConsoleMidiBinding &binding)
{
	send(binding, false);
}

bool ConsoleMidiFeedback::isEcho(MidiMessageType type, int channel, int number, bool on, int64_t nowMs)
{
	const auto it = m_sent.find({static_cast<int>(type), channel, number});
	if (it == m_sent.end())
		return false;
	const Sent sent = it->second;
	if (sent.on != on)
		return false;
	m_sent.erase(it);
	return nowMs - sent.atMs < kEchoMs;
}

void ConsoleMidiFeedback::send(const ConsoleMidiBinding &binding, bool on)
{
	if (!binding.isButton() || binding.type == MidiMessageType::PitchBend)
		return;
	const int status = binding.type == MidiMessageType::NoteOn ? 0x90 : 0xB0;
	m_send(binding, {static_cast<uint8_t>(status | (binding.channel & 0x0F)),
			 static_cast<uint8_t>(binding.number & 0x7F), static_cast<uint8_t>(on ? 127 : 0)});
}
