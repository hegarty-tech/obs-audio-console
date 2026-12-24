#include "ConsoleMidiFeedback.hpp"
#include "check.hpp"

using Bytes = std::array<uint8_t, 3>;
using T = ConsoleMidiTarget;
using M = MidiMessageType;

static std::vector<Bytes> g_sent;
static std::vector<ConsoleMidiBinding> g_bindings;

static ConsoleMidiFeedback start()
{
	g_sent.clear();
	g_bindings = {{"mic", T::Mute, M::ControlChange, 0, 45},
		      {"mic", T::Fader, M::ControlChange, 0, 5},
		      {"music", T::Mute, M::NoteOn, 2, 60}};
	return ConsoleMidiFeedback(g_bindings, [](const ConsoleMidiBinding &, const Bytes &b) { g_sent.push_back(b); });
}

static void sends_changes_once()
{
	auto f = start();
	f.setState("mic", T::Mute, true, 0);
	f.setState("mic", T::Mute, true, 0);
	f.setState("mic", T::Mute, false, 0);
	f.setState("music", T::Mute, true, 0);
	f.setState("mic", T::Solo, true, 0);  // not mapped
	f.setState("mic", T::Fader, true, 0); // not a button
	CHECK((g_sent == std::vector<Bytes>{{0xB0, 45, 127}, {0xB0, 45, 0}, {0x92, 60, 127}}));
}

static void repeats_state()
{
	auto f = start();
	f.resendAll(0); // nothing known yet
	CHECK(g_sent.empty());
	f.setState("mic", T::Mute, true, 0);
	f.resend(g_bindings[0], 0); // a momentary button clears its own light on release
	f.resendAll(0);
	CHECK((g_sent == std::vector<Bytes>(3, Bytes{0xB0, 45, 127})));
}

static void clears()
{
	auto f = start();
	f.setState("mic", T::Mute, true, 0);
	f.setState("music", T::Mute, true, 0);
	g_sent.clear();
	f.clear("mic");
	CHECK((g_sent == std::vector<Bytes>{{0xB0, 45, 0}}));
	f.clearAll();
	CHECK((g_sent == std::vector<Bytes>{{0xB0, 45, 0}, {0x92, 60, 0}}));
	f.resendAll(0);
	CHECK(g_sent.size() == 2);
}

static void spots_echo()
{
	auto f = start();
	f.setState("mic", T::Mute, true, 1000);
	CHECK(!f.isEcho(M::ControlChange, 0, 45, false, 1005)); // release
	CHECK(!f.isEcho(M::ControlChange, 0, 46, true, 1005));
	CHECK(f.isEcho(M::ControlChange, 0, 45, true, 1005));
	CHECK(!f.isEcho(M::ControlChange, 0, 45, true, 1010)); // only once
	f.setState("mic", T::Mute, false, 2000);
	f.setState("mic", T::Mute, true, 2000);
	CHECK(!f.isEcho(M::ControlChange, 0, 45, true, 2200)); // a real press
}

int main()
{
	sends_changes_once();
	repeats_state();
	clears();
	spots_echo();
	return g_failures ? 1 : 0;
}
