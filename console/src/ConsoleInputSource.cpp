#include "ConsoleInputSource.hpp"

#include <cstring>

using ConsoleInputRouting::Channels;

namespace {

constexpr const char *kDeviceKey = "device_id";
constexpr const char *kSavedId = "console_input_id";
constexpr const char *kSavedName = "console_input_name";

int obsOutputChannels()
{
	obs_audio_info info = {};
	return obs_get_audio_info(&info) ? static_cast<int>(get_audio_channels(info.speakers)) : 2;
}

/* Null unless the source is audio-only: re-pointing a camera would change its picture too. */
obs_property_t *deviceProperty(obs_source_t *source, const OBSProperties &props)
{
	const uint32_t flags = obs_source_get_output_flags(source);
	if ((flags & OBS_SOURCE_AUDIO) == 0 || (flags & OBS_SOURCE_VIDEO) != 0 || !props)
		return nullptr;
	obs_property_t *p = obs_properties_get(props, kDeviceKey);
	if (!p || obs_property_get_type(p) != OBS_PROPERTY_LIST ||
	    obs_property_list_format(p) != OBS_COMBO_FORMAT_STRING)
		return nullptr;
	return p;
}

QList<ConsoleInputDevice> devicesFrom(obs_property_t *p)
{
	QList<ConsoleInputDevice> devices;
	const size_t count = p ? obs_property_list_item_count(p) : 0;
	for (size_t i = 0; i < count; ++i) {
		devices.append({QString::fromUtf8(obs_property_list_item_string(p, i)),
				QString::fromUtf8(obs_property_list_item_name(p, i))});
	}
	return devices;
}

QString typeName(obs_source_t *source)
{
	const char *id = obs_source_get_id(source);
	const char *display = id ? obs_source_get_display_name(id) : nullptr;
	return QString::fromUtf8(display && *display ? display : id);
}

} // namespace

QList<ConsoleInputDevice> consoleInputDevices(obs_source_t *source)
{
	OBSProperties props = obs_source_properties(source);
	return devicesFrom(deviceProperty(source, props));
}

ConsoleInputState consoleInputState(obs_source_t *source)
{
	ConsoleInputState state;
	OBSProperties props = obs_source_properties(source);
	obs_property_t *p = deviceProperty(source, props);
	if (!p) {
		state.name = typeName(source);
		return state;
	}

	OBSDataAutoRelease settings = obs_source_get_settings(source);
	const char *deviceId = obs_data_get_string(settings, kDeviceKey);
	const char *type = obs_source_get_unversioned_id(source);

	state.editable = true;
	state.channelsEditable = type && strcmp(type, "coreaudio_input_capture") == 0;
	state.deviceId = QString::fromUtf8(deviceId);
	if (state.channelsEditable)
		state.channels = ConsoleInputRouting::readChannels(settings, deviceId, obsOutputChannels());

	OBSDataAutoRelease priv = obs_source_get_private_settings(source);
	for (const ConsoleInputDevice &device : devicesFrom(p)) {
		if (device.id != state.deviceId)
			continue;
		state.name = device.name;
		obs_data_set_string(priv, kSavedId, deviceId);
		obs_data_set_string(priv, kSavedName, device.name.toUtf8().constData());
		return state;
	}

	if (state.deviceId == QStringLiteral("default")) {
		state.name = QStringLiteral("Default");
		return state;
	}

	state.missing = true;
	state.name = strcmp(obs_data_get_string(priv, kSavedId), deviceId) == 0
			     ? QString::fromUtf8(obs_data_get_string(priv, kSavedName))
			     : state.deviceId;
	return state;
}

bool consoleApplyInput(obs_source_t *source, const QString &deviceId, const Channels &channels)
{
	const ConsoleInputState current = consoleInputState(source);
	if (!current.editable)
		return false;
	if (current.deviceId == deviceId && (!current.channelsEditable || current.channels == channels))
		return false;

	const std::optional<Channels> mapped = current.channelsEditable ? std::optional<Channels>(channels)
									 : std::nullopt;
	OBSDataAutoRelease update =
		ConsoleInputRouting::buildUpdate(deviceId.toStdString(), mapped, obsOutputChannels());
	obs_source_update(source, update);
	return true;
}
