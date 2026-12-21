#pragma once

#include <obs.hpp>

#include <optional>
#include <string>

/* Translates a console channel choice to and from the settings used by OBS's CoreAudio sources. */
namespace ConsoleInputRouting {

enum class Mode {
	All,    // OBS downmixes every device channel
	Mono,   // one input on both sides
	Pair,   // an odd/even stereo pair
	Custom, // any other channel map made in Properties
};

struct Channels {
	Mode mode = Mode::All;
	int first = 0; // 1-based device input; 0 for All and Custom
};

bool operator==(const Channels &a, const Channels &b);

/* Must match sanitize_device_name() in obs-studio's mac-audio.c, or OBS ignores the map. */
std::string sanitizeDeviceId(const std::string &deviceId);

/* Settings key naming the device input that feeds a 1-based OBS output channel. */
std::string channelKey(const std::string &deviceId, int output);

Channels readChannels(obs_data_t *settings, const std::string &deviceId, int obsChannels);

/* Without channels, only the device is set. */
OBSDataAutoRelease buildUpdate(const std::string &deviceId, const std::optional<Channels> &channels, int obsChannels);

std::string channelSuffix(const Channels &c);

/* Devices may report a blank name, or just the channel number. */
std::string inputLabel(int number, const std::string &rawName);

} // namespace ConsoleInputRouting
