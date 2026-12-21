#include "ConsoleInputRouting.hpp"

#include <algorithm>

namespace ConsoleInputRouting {

namespace {

constexpr const char *kDeviceKey = "device_id";
constexpr const char *kDownmixKey = "enable_downmix";
constexpr size_t kMaxDeviceIdLength = 64;

bool isAsciiAlnum(char c)
{
	return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

} // namespace

bool operator==(const Channels &a, const Channels &b)
{
	return a.mode == b.mode && a.first == b.first;
}

std::string sanitizeDeviceId(const std::string &deviceId)
{
	const size_t start = deviceId.size() > kMaxDeviceIdLength ? deviceId.size() - kMaxDeviceIdLength : 0;
	std::string out;
	for (size_t i = start; i < deviceId.size(); ++i) {
		const char c = deviceId[i];
		if (isAsciiAlnum(c))
			out += c;
		else if (c == '-' || c == ' ' || c == '_' || c == ':')
			out += '_';
	}
	return out;
}

std::string channelKey(const std::string &deviceId, int output)
{
	return "output-" + sanitizeDeviceId(deviceId) + "-" + std::to_string(output);
}

Channels readChannels(obs_data_t *settings, const std::string &deviceId, int obsChannels)
{
	if (obs_data_get_bool(settings, kDownmixKey))
		return {};

	auto input = [&](int output) {
		const long long v = obs_data_get_int(settings, channelKey(deviceId, output).c_str());
		return v > 0 ? static_cast<int>(v) : 0;
	};

	const Channels custom{Mode::Custom, 0};
	const int left = input(1);
	if (left == 0)
		return custom;
	for (int output = 3; output <= obsChannels; ++output) {
		if (input(output) != 0)
			return custom;
	}

	if (obsChannels < 2 || input(2) == left)
		return {Mode::Mono, left};
	if (left % 2 == 1 && input(2) == left + 1)
		return {Mode::Pair, left};
	return custom;
}

OBSDataAutoRelease buildUpdate(const std::string &deviceId, const std::optional<Channels> &channels, int obsChannels)
{
	OBSDataAutoRelease data = obs_data_create();
	obs_data_set_string(data, kDeviceKey, deviceId.c_str());
	if (!channels || channels->mode == Mode::Custom)
		return data;

	const bool downmix = channels->mode == Mode::All;
	obs_data_set_bool(data, kDownmixKey, downmix);
	if (downmix)
		return data;

	for (int output = 1; output <= obsChannels; ++output) {
		int input = -1;
		if (output == 1)
			input = channels->first;
		else if (output == 2)
			input = channels->mode == Mode::Pair ? channels->first + 1 : channels->first;
		obs_data_set_int(data, channelKey(deviceId, output).c_str(), input);
	}
	return data;
}

std::string channelSuffix(const Channels &c)
{
	switch (c.mode) {
	case Mode::Mono:
		return std::to_string(c.first);
	case Mode::Pair:
		return std::to_string(c.first) + "-" + std::to_string(c.first + 1);
	case Mode::Custom:
		return "custom";
	case Mode::All:
		break;
	}
	return {};
}

std::string inputLabel(int number, const std::string &rawName)
{
	const bool numeric = std::all_of(rawName.begin(), rawName.end(), [](char c) { return c >= '0' && c <= '9'; });
	return numeric ? "Input " + std::to_string(number) : rawName;
}

} // namespace ConsoleInputRouting
