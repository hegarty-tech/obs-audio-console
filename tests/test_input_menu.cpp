#include "ConsoleInputSlot.hpp"
#include "check.hpp"
#include "obs_shutdown.hpp"

#include <QApplication>
#include <QMenu>

using namespace ConsoleInputRouting;

static obs_properties_t *deviceProperties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *list =
		obs_properties_add_list(props, "device_id", "Device", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	// Ids unknown to CoreAudio have no inputs to list, so each device is a plain entry.
	obs_property_list_add_string(list, "Mic & Co", "test-a");
	obs_property_list_add_string(list, "Other", "test-b");
	return props;
}

static void picks_from_menu(obs_source_t *source)
{
	QMenu menu;
	QString pickedId;
	Channels picked;
	consoleFillInputMenu(&menu, source, [&](const QString &id, Channels c) {
		pickedId = id;
		picked = c;
	});
	CHECK(menu.actions().size() == 2);
	QAction *current = menu.actions()[0];
	QAction *other = menu.actions()[1];
	CHECK(current->text() == "Mic && Co");
	CHECK(current->isChecked());
	CHECK(!other->isChecked());

	// Re-picking the ticked device must keep a map made in Properties.
	current->trigger();
	CHECK(pickedId == "test-a");
	CHECK((picked == Channels{Mode::Custom, 0}));

	other->trigger();
	CHECK(pickedId == "test-b");
	CHECK(picked == Channels{});
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	if (!obs_startup("en-US", nullptr, nullptr))
		return 2;
	obs_source_info info = {};
	info.id = "coreaudio_input_capture";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = [](void *) { return "Fake"; };
	info.create = [](obs_data_t *, obs_source_t *source) -> void * { return source; };
	info.destroy = [](void *) {};
	info.update = [](void *, obs_data_t *) {};
	info.get_properties = deviceProperties;
	obs_register_source(&info);
	{
		OBSDataAutoRelease settings = obs_data_create();
		obs_data_set_string(settings, "device_id", "test-a");
		obs_data_set_bool(settings, "enable_downmix", false);
		obs_data_set_int(settings, channelKey("test-a", 1).c_str(), 1); // left side only
		OBSSourceAutoRelease source = obs_source_create(info.id, "mic", settings, nullptr);
		picks_from_menu(source);
	}
	shutdownObs();
	return g_failures ? 1 : 0;
}
