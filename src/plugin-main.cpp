#include "ConsoleDock.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

// Target OBS 33.0.0 ABI so the plugin loads on both OBS 33.0.x and 33.1.x+.
#undef LIBOBS_API_VER
#define LIBOBS_API_VER MAKE_SEMANTIC_VERSION(33, 0, 0)

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-audio-console", "en-US")

const char *obs_module_name(void)
{
	return "OBS Audio Console";
}

const char *obs_module_description(void)
{
	return "DAW-style audio mixer dock with inserts, track colors, drag-to-reorder, VCA Master, and CoreMIDI Learn.";
}

bool obs_module_load(void)
{
	auto *dock = new ConsoleDock();
	obs_frontend_add_dock_by_id("obs_audio_console_dock", "Audio Console", dock);
	blog(LOG_INFO, "[obs-audio-console] Loaded Audio Console dock plugin");
	return true;
}

void obs_module_unload(void)
{
	blog(LOG_INFO, "[obs-audio-console] Unloaded Audio Console dock plugin");
}
