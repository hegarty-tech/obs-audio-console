#include "ConsoleMidiInput.hpp"
#include "check.hpp"

#include <unistd.h>

#include <vector>

static std::vector<ConsoleMidiEvent> parse(const std::vector<uint8_t> &bytes)
{
	std::vector<ConsoleMidiEvent> events;
	consoleParseMidi(bytes.data(), bytes.size(), [&](const ConsoleMidiEvent &e) { events.push_back(e); });
	return events;
}

static void reads_messages()
{
	// CC 7 = 127 on ch 1, note 60 on ch 2, full pitch bend on ch 3
	const auto events = parse({0xB0, 7, 127, 0x91, 60, 127, 0xE2, 0x7F, 0x7F});
	CHECK(events.size() == 3);
	if (events.size() != 3)
		return;
	CHECK(events[0].type == MidiMessageType::ControlChange);
	CHECK(events[0].channel == 0 && events[0].number == 7);
	CHECK(events[0].value == 1.0f && events[0].press);
	CHECK(events[1].type == MidiMessageType::NoteOn);
	CHECK(events[1].channel == 1 && events[1].number == 60 && events[1].press);
	CHECK(events[2].type == MidiMessageType::PitchBend);
	CHECK(events[2].channel == 2 && events[2].value == 1.0f);
	CHECK(!parse({0xB0, 7, 63}).at(0).press);
}

static void skips_other_messages()
{
	// aftertouch, program change, clock, then a control change
	const auto events = parse({0xA0, 60, 9, 0xC0, 5, 0xF8, 0xB0, 1, 64});
	CHECK(events.size() == 1);
	CHECK(events.size() == 1 && events[0].number == 1 && events[0].press);
}

static void reports_released_notes()
{
	for (const auto &events : {parse({0x81, 60, 64}), parse({0x91, 60, 0})}) {
		CHECK(events.size() == 1);
		CHECK(events.size() == 1 && events[0].type == MidiMessageType::NoteOn && events[0].channel == 1 &&
		      events[0].number == 60 && events[0].value == 0.0f && !events[0].press);
	}
}

static void ignores_truncated_messages()
{
	CHECK(parse({}).empty());
	CHECK(parse({0xB0}).empty());
	CHECK(parse({0xB0, 7}).empty());
	CHECK(parse({0x90, 60}).empty());
	CHECK(parse({0x80}).empty());
	CHECK(parse({0xC0}).empty());
}

/* CoreMIDI packets can be 65535 bytes long; a 16-bit index wrapped to the start and never finished. */
static void finishes_longest_packet()
{
	std::vector<uint8_t> bytes(65535, 0);
	for (size_t i = 1; i < bytes.size(); i += 3)
		bytes[i] = 0xA0;
	alarm(5);
	CHECK(parse(bytes).empty());
	alarm(0);
}

static void names_stay_put()
{
	ConsoleMidiSourceNames names;
	const QString *first = names.intern("Controller");
	for (int i = 0; i < 1000; ++i)
		names.intern(QString::number(i));
	CHECK(names.intern("Controller") == first);
	CHECK(*first == "Controller");
}

int main()
{
	reads_messages();
	skips_other_messages();
	reports_released_notes();
	ignores_truncated_messages();
	names_stay_put();
	finishes_longest_packet();
	return g_failures ? 1 : 0;
}
