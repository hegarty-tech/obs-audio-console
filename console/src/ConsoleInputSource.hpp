#pragma once

#include "ConsoleInputRouting.hpp"

#include <QList>
#include <QString>

struct ConsoleInputDevice {
	QString id;
	QString name;
};

struct ConsoleInputState {
	bool editable = false;         // audio-only source with a device list
	bool channelsEditable = false; // OBS lets this source type map device channels
	bool missing = false;          // selected device is not connected
	QString deviceId;
	QString name; // device name, or the source type's name when not editable
	ConsoleInputRouting::Channels channels;
};

QList<ConsoleInputDevice> consoleInputDevices(obs_source_t *source);

/* Remembers the device's name on the source, so it can still be shown once unplugged. */
ConsoleInputState consoleInputState(obs_source_t *source);

/* Returns false when nothing changed or the source is not editable. */
bool consoleApplyInput(obs_source_t *source, const QString &deviceId, const ConsoleInputRouting::Channels &channels);
