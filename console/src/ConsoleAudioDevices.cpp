#include "ConsoleAudioDevices.hpp"

#include "ConsoleInputRouting.hpp"

#include <QCoreApplication>
#include <QMetaObject>

#include <algorithm>
#include <vector>

#ifdef __APPLE__
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#endif

ConsoleAudioDevices *ConsoleAudioDevices::instance()
{
	static ConsoleAudioDevices *s_inst = nullptr;
	if (!s_inst)
		s_inst = new ConsoleAudioDevices(QCoreApplication::instance());
	return s_inst;
}

#ifdef __APPLE__
namespace {

constexpr UInt32 kMaxInputs = 64; // MAX_DEVICE_INPUT_CHANNELS in libobs

constexpr AudioObjectPropertyAddress kWatched[] = {
	{kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain},
	{kAudioHardwarePropertyDefaultInputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain},
};

OSStatus hardwareChanged(AudioObjectID, UInt32, const AudioObjectPropertyAddress *, void *context)
{
	auto *self = static_cast<ConsoleAudioDevices *>(context);
	QMetaObject::invokeMethod(self, &ConsoleAudioDevices::devicesChanged, Qt::QueuedConnection);
	return noErr;
}

QString stringProperty(AudioObjectID object, const AudioObjectPropertyAddress &address)
{
	CFStringRef value = nullptr;
	UInt32 size = sizeof(value);
	if (AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value) != noErr || !value)
		return {};
	const QString result = QString::fromCFString(value);
	CFRelease(value);
	return result;
}

AudioDeviceID findDevice(const QString &uid)
{
	if (uid == QStringLiteral("default")) {
		AudioDeviceID id = kAudioObjectUnknown;
		UInt32 size = sizeof(id);
		return AudioObjectGetPropertyData(kAudioObjectSystemObject, &kWatched[1], 0, nullptr, &size, &id) ==
				       noErr
			       ? id
			       : kAudioObjectUnknown;
	}

	UInt32 size = 0;
	if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &kWatched[0], 0, nullptr, &size) != noErr)
		return kAudioObjectUnknown;
	std::vector<AudioDeviceID> ids(size / sizeof(AudioDeviceID));
	if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &kWatched[0], 0, nullptr, &size, ids.data()) != noErr)
		return kAudioObjectUnknown;
	ids.resize(size / sizeof(AudioDeviceID));

	const AudioObjectPropertyAddress uidAddress = {kAudioDevicePropertyDeviceUID, kAudioObjectPropertyScopeGlobal,
						       kAudioObjectPropertyElementMain};
	for (AudioDeviceID id : ids) {
		if (stringProperty(id, uidAddress) == uid)
			return id;
	}
	return kAudioObjectUnknown;
}

UInt32 inputCount(AudioDeviceID device)
{
	const AudioObjectPropertyAddress address = {kAudioDevicePropertyStreamConfiguration,
						    kAudioDevicePropertyScopeInput, kAudioObjectPropertyElementMain};
	UInt32 size = 0;
	if (AudioObjectGetPropertyDataSize(device, &address, 0, nullptr, &size) != noErr ||
	    size < offsetof(AudioBufferList, mBuffers))
		return 0;
	// Vector of AudioBufferList keeps the variable-length struct correctly aligned.
	std::vector<AudioBufferList> storage(size / sizeof(AudioBufferList) + 1);
	if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, storage.data()) != noErr)
		return 0;
	const AudioBufferList *list = storage.data();
	UInt32 total = 0;
	for (UInt32 i = 0; i < list->mNumberBuffers; ++i)
		total += list->mBuffers[i].mNumberChannels;
	return std::min(total, kMaxInputs);
}

} // namespace

ConsoleAudioDevices::ConsoleAudioDevices(QObject *parent) : QObject(parent)
{
	for (const auto &address : kWatched)
		AudioObjectAddPropertyListener(kAudioObjectSystemObject, &address, hardwareChanged, this);
}

ConsoleAudioDevices::~ConsoleAudioDevices()
{
	for (const auto &address : kWatched)
		AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &address, hardwareChanged, this);
}

QStringList ConsoleAudioDevices::inputNames(const QString &uid) const
{
	const AudioDeviceID device = findDevice(uid);
	if (device == kAudioObjectUnknown)
		return {};

	QStringList names;
	const UInt32 count = inputCount(device);
	for (UInt32 n = 1; n <= count; ++n) {
		const QString raw = stringProperty(
			device, {kAudioObjectPropertyElementName, kAudioDevicePropertyScopeInput, n});
		names << QString::fromStdString(
			ConsoleInputRouting::inputLabel(static_cast<int>(n), raw.trimmed().toStdString()));
	}
	return names;
}

#else

ConsoleAudioDevices::ConsoleAudioDevices(QObject *parent) : QObject(parent) {}
ConsoleAudioDevices::~ConsoleAudioDevices() = default;

QStringList ConsoleAudioDevices::inputNames(const QString &) const
{
	return {};
}

#endif
