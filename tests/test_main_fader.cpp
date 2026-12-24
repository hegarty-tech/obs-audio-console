#include "ConsoleChannelStrip.hpp"
#include "ConsoleConfig.hpp"
#include "ConsoleDock.hpp"
#include "ConsoleWidgets.hpp"
#include "check.hpp"
#include "obs_shutdown.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/platform.h>

#include <QApplication>
#include <QEventLoop>
#include <QLabel>
#include <QMouseEvent>

#include <cmath>
#include <memory>
#include <thread>
#include <vector>

/* Stand-ins for the OBS window. The module pointer stays null, so no config file is touched. */
OBS_DECLARE_MODULE()
bool obs_module_load(void)
{
	return true;
}
void obsConsoleLowerFloatingDockLevel(QWidget *) {}

static obs_frontend_event_cb g_eventCallback = nullptr;
static void *g_eventData = nullptr;

extern "C" {
bool obs_frontend_streaming_active(void) { return false; }
bool obs_frontend_recording_active(void) { return false; }
void obs_frontend_open_source_filters(obs_source_t *) {}
void obs_frontend_open_source_properties(obs_source_t *) {}
config_t *obs_frontend_get_profile_config(void) { return nullptr; }
obs_source_t *obs_frontend_get_current_scene(void) { return nullptr; }
void obs_frontend_add_event_callback(obs_frontend_event_cb callback, void *data)
{
	g_eventCallback = callback;
	g_eventData = data;
}
void obs_frontend_remove_event_callback(obs_frontend_event_cb, void *) { g_eventCallback = nullptr; }
}

static void settle()
{
	for (int i = 0; i < 5; ++i) {
		QCoreApplication::processEvents();
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	}
}

static void frontend(obs_frontend_event event)
{
	if (g_eventCallback)
		g_eventCallback(event, g_eventData);
	settle();
}

static bool near(float a, float b, float tolerance = 0.001f)
{
	return std::abs(a - b) <= tolerance;
}

static OBSSourceAutoRelease make(const char *name, float volume = 1.0f, float balance = 0.5f)
{
	OBSSourceAutoRelease source = obs_source_create("fake_audio", name, nullptr, nullptr);
	obs_source_set_volume(source, volume);
	obs_source_set_balance_value(source, balance);
	return source;
}

static std::unique_ptr<ConsoleDock> openDock()
{
	auto dock = std::make_unique<ConsoleDock>();
	frontend(OBS_FRONTEND_EVENT_FINISHED_LOADING);
	return dock;
}

static ConsoleMainStrip *mainStrip(ConsoleDock &dock)
{
	return dock.findChild<ConsoleMainStrip *>();
}

struct Shown {
	float fader = -1.0f;
	float pan = -1.0f;
	QString db;
	ConsoleMeter *meter = nullptr;
	ConsoleFader *faderWidget = nullptr;
};

static Shown shown(ConsoleDock &dock, const char *name)
{
	Shown out;
	for (auto *strip : dock.findChildren<ConsoleChannelStrip *>()) {
		if (strip->sourceName() != name)
			continue;
		out.faderWidget = strip->findChild<ConsoleFader *>();
		out.fader = out.faderWidget->deflection();
		out.pan = strip->findChild<ConsolePanKnob *>()->balance();
		out.meter = strip->findChild<ConsoleMeter *>();
		for (auto *label : strip->findChildren<QLabel *>()) {
			if (label->text().endsWith(" dB"))
				out.db = label->text();
		}
	}
	return out;
}

/* Level OBS gives each side for a source. */
static std::array<float, 2> heard(obs_source_t *source)
{
	auto gains = consoleBalanceGains(obs_source_get_balance_value(source));
	const float volume = obs_source_get_volume(source);
	return {gains[0] * volume, gains[1] * volume};
}

static float meterDb(obs_source_t *source, ConsoleMeter *meter, float amplitude)
{
	std::vector<float> samples(480, amplitude);
	obs_source_audio audio = {};
	audio.data[0] = audio.data[1] = reinterpret_cast<const uint8_t *>(samples.data());
	audio.frames = 480;
	audio.speakers = SPEAKERS_STEREO;
	audio.format = AUDIO_FORMAT_FLOAT_PLANAR;
	audio.samples_per_sec = 48000;
	audio.timestamp = os_gettime_ns();
	obs_source_output_audio(source, &audio);
	return meter->currentPeakDb();
}

static void combines_exactly()
{
	for (float own : {0.0f, 0.25f, 0.5f, 0.7f, 1.0f}) {
		for (float main : {0.0f, 0.3f, 0.5f, 0.75f, 1.0f}) {
			const ConsoleLevel out = consoleUnderMain({0.8f, own}, {0.5f, main});
			const auto a = consoleBalanceGains(own);
			const auto b = consoleBalanceGains(main);
			const auto c = consoleBalanceGains(out.balance);
			CHECK(near(c[0] * out.volume, 0.4f * a[0] * b[0], 0.006f));
			CHECK(near(c[1] * out.volume, 0.4f * a[1] * b[1], 0.006f));
			CHECK(out.volume <= 0.4001f);
		}
	}
	CHECK(consoleUnderMain({0.8f, 0.25f}, {0.5f, 0.75f}, false).balance == 0.25f);
	CHECK(near(consoleUnderMain({0.8f, 0.25f}, {0.5f, 0.75f}, false).volume, 0.4f));
}

static void inputs_stay_put()
{
	OBSSourceAutoRelease mic = make("Mic", 0.5f, 0.25f);
	OBSSourceAutoRelease music = make("Music", 0.1f);
	auto dock = openDock();
	const Shown mic0 = shown(*dock, "Mic");
	const Shown music0 = shown(*dock, "Music");
	CHECK(mic0.fader > 0.0f && mic0.fader < 1.0f);
	CHECK(mic0.db == "-6.0 dB");

	for (float main : {0.6f, 0.2f, 0.0f, 0.4f}) {
		mainStrip(*dock)->setMasterDeflection(main);
		settle();
		CHECK(shown(*dock, "Mic").fader == mic0.fader);
		CHECK(shown(*dock, "Mic").db == mic0.db);
		CHECK(shown(*dock, "Music").fader == music0.fader);
		CHECK(obs_source_get_volume(mic) < 0.5f);
		CHECK(near(obs_source_get_volume(music) * 5.0f, obs_source_get_volume(mic)));
	}
	mainStrip(*dock)->setMasterDeflection(0.0f);
	CHECK(obs_source_get_volume(mic) == 0.0f);

	mainStrip(*dock)->setMasterDeflection(1.0f);
	for (float pan : {0.8f, 0.0f, 1.0f}) {
		mainStrip(*dock)->setMasterBalance(pan);
		settle();
		CHECK(shown(*dock, "Mic").pan == mic0.pan);
		CHECK(shown(*dock, "Music").pan == 0.5f);
		CHECK(near(obs_source_get_balance_value(music), pan));
	}
	mainStrip(*dock)->setMasterBalance(0.5f);
	settle();
	CHECK(near(obs_source_get_volume(mic), 0.5f));
	CHECK(near(obs_source_get_balance_value(mic), 0.25f));
	CHECK(near(obs_source_get_volume(music), 0.1f));

	// Nothing is left in the scene file once Main is back at 0 dB and center
	OBSDataAutoRelease priv = obs_source_get_private_settings(mic);
	CHECK(!obs_data_has_user_value(priv, "console_own_volume"));
}

static void input_fader_under_main()
{
	OBSSourceAutoRelease mic = make("Mic", 0.5f);
	auto dock = openDock();
	mainStrip(*dock)->setMasterDeflection(0.5f);
	const float gain = obs_source_get_volume(mic) / 0.5f;

	auto *fader = shown(*dock, "Mic").faderWidget;
	QMouseEvent click(QEvent::MouseButtonDblClick, QPointF(5, 5), QPointF(5, 5), Qt::LeftButton, Qt::LeftButton,
			  Qt::NoModifier);
	QCoreApplication::sendEvent(fader, &click);
	settle();
	CHECK(shown(*dock, "Mic").fader == 1.0f);
	CHECK(shown(*dock, "Mic").db == "0.0 dB");
	CHECK(near(obs_source_get_volume(mic), gain));
	mainStrip(*dock)->setMasterDeflection(1.0f);
	CHECK(near(obs_source_get_volume(mic), 1.0f));
}

static void meters_show_own_level()
{
	OBSSourceAutoRelease mic = make("Mic", 0.5f, 0.3f);
	auto dock = openDock();
	auto *meter = shown(*dock, "Mic").meter;
	const float before = meterDb(mic, meter, 0.5f);
	CHECK(before > -14.0f && before < -12.0f);
	for (float main : {0.5f, 0.0f, 1.0f}) {
		for (float pan : {0.5f, 0.75f, 0.2f, 0.0f}) {
			mainStrip(*dock)->setMasterDeflection(main);
			mainStrip(*dock)->setMasterBalance(pan);
			CHECK(meterDb(mic, meter, 0.5f) < before + 0.1f); // no jump that could light CLIP
			CHECK(near(meterDb(mic, meter, 0.5f), before, 0.1f));
		}
	}
	// Hard right leaves only the right side, which this left-panned track has less of
	mainStrip(*dock)->setMasterBalance(1.0f);
	meterDb(mic, meter, 0.5f);
	const float right = meterDb(mic, meter, 0.5f);
	CHECK(right > before - 8.0f && right < before);
	mainStrip(*dock)->setMasterBalance(0.5f);
}

static void changed_elsewhere()
{
	OBSSourceAutoRelease mic = make("Mic", 0.5f);
	auto dock = openDock();
	mainStrip(*dock)->setMasterDeflection(0.5f);
	settle();
	const float applied = obs_source_get_volume(mic);
	std::thread([&]() { obs_source_set_volume(mic, applied * 0.5f); }).join();
	settle();
	CHECK(near(obs_source_get_volume(mic), applied * 0.5f));
	CHECK(shown(*dock, "Mic").db == "-12.0 dB");
	mainStrip(*dock)->setMasterDeflection(1.0f);
	CHECK(near(obs_source_get_volume(mic), 0.25f));

	// With Main all the way down it stays silent but keeps the new setting
	mainStrip(*dock)->setMasterDeflection(0.0f);
	obs_source_set_volume(mic, 0.5f);
	settle();
	CHECK(obs_source_get_volume(mic) == 0.0f);
	mainStrip(*dock)->setMasterDeflection(1.0f);
	CHECK(near(obs_source_get_volume(mic), 0.5f));
}

static void new_and_duplicated_sources_follow()
{
	OBSSourceAutoRelease mic = make("Mic", 0.5f, 0.3f);
	auto dock = openDock();
	mainStrip(*dock)->setMasterDeflection(0.5f);
	mainStrip(*dock)->setMasterBalance(0.7f);
	OBSSourceAutoRelease added = make("Added");
	OBSSourceAutoRelease copy = obs_source_duplicate(mic, "Copy", false);
	settle();
	CHECK(shown(*dock, "Added").fader == 1.0f);
	CHECK(obs_source_get_volume(added) < 0.5f);
	CHECK(shown(*dock, "Copy").db == "-6.0 dB");
	mainStrip(*dock)->setMasterDeflection(1.0f);
	mainStrip(*dock)->setMasterBalance(0.5f);
	CHECK(near(obs_source_get_volume(added), 1.0f));
	CHECK(near(obs_source_get_volume(copy), 0.5f));
}

static void survives_restart(float mainDeflection)
{
	OBSDataAutoRelease saved;
	std::array<float, 2> before = {};
	{
		OBSSourceAutoRelease mic = make("Mic", 0.5f, 0.3f);
		auto dock = openDock();
		mainStrip(*dock)->setMasterDeflection(mainDeflection);
		mainStrip(*dock)->setMasterBalance(0.7f);
		settle();
		before = heard(mic);
		saved = obs_save_source(mic);
		frontend(OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP);
		frontend(OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN);
		obs_source_remove(mic);
	}
	auto dock = std::make_unique<ConsoleDock>();
	OBSSourceAutoRelease mic = obs_load_source(saved);
	settle(); // OBS handles events while loading
	CHECK(shown(*dock, "Mic").faderWidget == nullptr);
	frontend(OBS_FRONTEND_EVENT_FINISHED_LOADING);
	CHECK(near(mainStrip(*dock)->masterDeflection(), mainDeflection));
	CHECK(near(mainStrip(*dock)->masterBalance(), 0.7f));
	CHECK(shown(*dock, "Mic").db == "-6.0 dB");
	CHECK(near(shown(*dock, "Mic").pan, 0.3f));
	CHECK(near(heard(mic)[0], before[0]) && near(heard(mic)[1], before[1]));

	frontend(OBS_FRONTEND_EVENT_PROFILE_CHANGED); // rebuilds every strip
	CHECK(shown(*dock, "Mic").db == "-6.0 dB");
	CHECK(near(heard(mic)[0], before[0]) && near(heard(mic)[1], before[1]));

	mainStrip(*dock)->setMasterDeflection(1.0f);
	mainStrip(*dock)->setMasterBalance(0.5f);
	frontend(OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN);
	CHECK(near(obs_source_get_volume(mic), 0.5f));
	CHECK(near(obs_source_get_balance_value(mic), 0.3f));
	obs_source_remove(mic);
}

static void mono_output_ignores_pan()
{
	OBSSourceAutoRelease mic = make("Mic", 0.5f, 0.3f);
	auto dock = openDock();
	auto *meter = shown(*dock, "Mic").meter;
	const float before = meterDb(mic, meter, 0.5f);
	mainStrip(*dock)->setMasterDeflection(0.5f);
	const float volume = obs_source_get_volume(mic);
	mainStrip(*dock)->setMasterBalance(0.9f);
	CHECK(obs_source_get_volume(mic) == volume);
	CHECK(near(obs_source_get_balance_value(mic), 0.3f));
	meterDb(mic, meter, 0.5f);
	CHECK(near(meterDb(mic, meter, 0.5f), before, 0.1f));
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	if (!obs_startup("en-US", nullptr, nullptr))
		return 2;
	obs_audio_info audio = {48000, SPEAKERS_STEREO};
	if (!obs_reset_audio(&audio))
		return 2;
	obs_source_info info = {};
	info.id = "fake_audio";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = [](void *) { return "Fake"; };
	info.create = [](obs_data_t *, obs_source_t *source) -> void * { return source; };
	info.destroy = [](void *) {};
	obs_register_source(&info);

	combines_exactly();
	inputs_stay_put();
	input_fader_under_main();
	meters_show_own_level();
	changed_elsewhere();
	new_and_duplicated_sources_follow();
	survives_restart(0.5f);
	survives_restart(0.0f);

	settle();
	audio.speakers = SPEAKERS_MONO;
	if (!obs_reset_audio(&audio))
		return 2;
	mono_output_ignores_pan();

	settle();
	shutdownObs();
	return g_failures ? 1 : 0;
}
