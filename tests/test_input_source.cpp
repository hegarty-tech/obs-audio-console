#include "ConsoleInputSource.hpp"
#include "check.hpp"
#include "obs_shutdown.hpp"

using namespace ConsoleInputRouting;

static int g_updates = 0;
static int g_propertyReads = 0;
static int g_liveCallbacks = 0;
static bool g_devAConnected = true;

static obs_properties_t *deviceProperties(void *data)
{
	++g_propertyReads;
	obs_properties_t *props = obs_properties_create();
	obs_property_t *list =
		obs_properties_add_list(props, "device_id", "Device", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	if (g_devAConnected)
		obs_property_list_add_string(list, "Dev A", "a");
	obs_property_list_add_string(list, "Twin", "t1");
	obs_property_list_add_string(list, "Twin", "t2");
	// OBS's CoreAudio callbacks crash on a live source whose mapped device has gone.
	obs_property_set_modified_callback2(
		list,
		[](void *instance, obs_properties_t *, obs_property_t *, obs_data_t *) {
			if (instance)
				++g_liveCallbacks;
			return false;
		},
		data);
	return props;
}

static void registerFake(const char *id, uint32_t flags, bool withDevices)
{
	obs_source_info info = {};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = flags;
	info.get_name = [](void *) { return "Fake Type"; };
	info.create = [](obs_data_t *, obs_source_t *source) -> void * { return source; };
	info.destroy = [](void *) {};
	info.update = [](void *, obs_data_t *) { ++g_updates; };
	info.get_defaults = [](obs_data_t *settings) { obs_data_set_default_bool(settings, "enable_downmix", true); };
	if (withDevices)
		info.get_properties = deviceProperties;
	obs_register_source(&info);
}

static OBSSourceAutoRelease make(const char *id, const char *device)
{
	OBSDataAutoRelease settings = obs_data_create();
	if (device)
		obs_data_set_string(settings, "device_id", device);
	return obs_source_create(id, id, settings, nullptr);
}

static const Channels kMono3{Mode::Mono, 3};

static void applies_once()
{
	OBSSourceAutoRelease s = make("coreaudio_input_capture", "t1");
	const int before = g_updates;
	CHECK(consoleApplyInput(s, "a", kMono3));
	CHECK(g_updates == before + 1);
	const ConsoleInputState st = consoleInputState(s);
	CHECK(st.editable);
	CHECK(st.channelsEditable);
	CHECK(!st.missing);
	CHECK(st.deviceId == "a");
	CHECK(st.name == "Dev A");
	CHECK(st.channels == kMono3);
}

static void skips_same_choice()
{
	OBSSourceAutoRelease s = make("coreaudio_input_capture", "t1");
	CHECK(consoleApplyInput(s, "a", kMono3));
	const int before = g_updates;
	CHECK(!consoleApplyInput(s, "a", kMono3));
	CHECK(g_updates == before);
}

static void same_name_devices_use_id()
{
	OBSSourceAutoRelease s = make("coreaudio_input_capture", "t1");
	CHECK(consoleInputDevices(s).size() == 3);
	CHECK(consoleApplyInput(s, "t2", Channels{}));
	const ConsoleInputState st = consoleInputState(s);
	CHECK(st.deviceId == "t2");
	CHECK(st.name == "Twin");
}

static void applies_missing_device()
{
	OBSSourceAutoRelease s = make("coreaudio_input_capture", "a");
	CHECK(consoleApplyInput(s, "gone", Channels{}));
	const ConsoleInputState st = consoleInputState(s);
	CHECK(st.missing);
	CHECK(st.deviceId == "gone");
	CHECK(st.name == "gone");
}

static void remembers_name()
{
	OBSSourceAutoRelease s = make("coreaudio_input_capture", "a");
	CHECK(consoleInputState(s).name == "Dev A");
	g_devAConnected = false;
	ConsoleInputState st = consoleInputState(s);
	CHECK(st.missing);
	CHECK(st.name == "Dev A");
	// A remembered name must not leak onto a different missing device.
	CHECK(consoleApplyInput(s, "gone", Channels{}));
	CHECK(consoleInputState(s).name == "gone");
	g_devAConnected = true;
}

static void coreaudio_never_runs_live_callbacks()
{
	OBSSourceAutoRelease s = make("coreaudio_input_capture", "a");
	g_liveCallbacks = 0;
	consoleInputState(s);
	consoleInputDevices(s);
	consoleApplyInput(s, "gone", kMono3);
	const ConsoleInputState st = consoleInputState(s);
	CHECK(st.missing);
	CHECK(st.channels == kMono3);
	CHECK(g_liveCallbacks == 0);
}

static void video_properties_not_read()
{
	OBSSourceAutoRelease s = make("fake_camera", "t1");
	g_propertyReads = 0;
	consoleInputState(s);
	consoleInputDevices(s);
	CHECK(g_propertyReads == 0);
}

static void default_not_missing()
{
	OBSSourceAutoRelease s = make("coreaudio_input_capture", "default");
	const ConsoleInputState st = consoleInputState(s);
	CHECK(st.editable);
	CHECK(!st.missing);
	CHECK(!st.name.isEmpty());
}

static void other_type()
{
	OBSSourceAutoRelease s = make("fake_other", "t1");
	CHECK(consoleInputState(s).editable);
	CHECK(!consoleInputState(s).channelsEditable);
	CHECK(consoleApplyInput(s, "a", Channels{}));
	OBSDataAutoRelease settings = obs_source_get_settings(s);
	CHECK(!obs_data_has_user_value(settings, "enable_downmix"));
	CHECK(consoleInputState(s).deviceId == "a");
}

static void camera()
{
	OBSSourceAutoRelease s = make("fake_camera", "t1");
	CHECK(!consoleInputState(s).editable);
	const int before = g_updates;
	CHECK(!consoleApplyInput(s, "a", Channels{}));
	CHECK(g_updates == before);
	OBSDataAutoRelease settings = obs_source_get_settings(s);
	CHECK(std::string(obs_data_get_string(settings, "device_id")) == "t1");
}

static void plain()
{
	OBSSourceAutoRelease s = make("fake_plain", nullptr);
	CHECK(!consoleInputState(s).editable);
	CHECK(consoleInputState(s).name == "Fake Type");
}

int main()
{
	if (!obs_startup("en-US", nullptr, nullptr))
		return 2;
	registerFake("coreaudio_input_capture", OBS_SOURCE_AUDIO, true);
	registerFake("fake_other", OBS_SOURCE_AUDIO, true);
	registerFake("fake_camera", OBS_SOURCE_AUDIO | OBS_SOURCE_ASYNC_VIDEO, true);
	registerFake("fake_plain", OBS_SOURCE_AUDIO, false);

	applies_once();
	skips_same_choice();
	same_name_devices_use_id();
	applies_missing_device();
	remembers_name();
	coreaudio_never_runs_live_callbacks();
	video_properties_not_read();
	default_not_missing();
	other_type();
	camera();
	plain();

	shutdownObs();
	return g_failures ? 1 : 0;
}
