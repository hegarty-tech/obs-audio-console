#include "ConsoleMidi.hpp"

#include "ConsoleConfig.hpp"

#include <obs-module.h>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QMetaObject>

#include <algorithm>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#endif

QString ConsoleMidiBinding::displayLabel() const
{
	const int ch = channel + 1;
	switch (type) {
	case MidiMessageType::ControlChange:
		return QStringLiteral("Ch %1 · CC %2").arg(ch).arg(number);
	case MidiMessageType::NoteOn:
		return QStringLiteral("Ch %1 · Note %2").arg(ch).arg(number);
	case MidiMessageType::PitchBend:
		return QStringLiteral("Ch %1 · PitchBend").arg(ch);
	}
	return {};
}

bool ConsoleMidiBinding::matchesMessage(MidiMessageType t, int ch, int num) const
{
	if (type != t || channel != ch)
		return false;
	if (type == MidiMessageType::PitchBend)
		return true;
	return number == num;
}

QString ConsoleMidiManager::targetName(ConsoleMidiTarget target)
{
	switch (target) {
	case ConsoleMidiTarget::Fader:
		return QStringLiteral("Fader");
	case ConsoleMidiTarget::Pan:
		return QStringLiteral("Pan");
	case ConsoleMidiTarget::Mute:
		return QStringLiteral("Mute");
	case ConsoleMidiTarget::Solo:
		return QStringLiteral("Solo");
	case ConsoleMidiTarget::Monitor:
		return QStringLiteral("Monitor");
	case ConsoleMidiTarget::PluginOpen:
		return QStringLiteral("Open Plugin UI");
	case ConsoleMidiTarget::PluginBypass:
		return QStringLiteral("Bypass Plugin");
	}
	return {};
}

struct ConsoleMidiManager::PlatformData {
#ifdef __APPLE__
	MIDIClientRef client = 0;
	MIDIPortRef inputPort = 0;
	std::vector<MIDIEndpointRef> connectedSources;
	std::vector<QString> sourceNames;
#endif
};

ConsoleMidiManager *ConsoleMidiManager::instance()
{
	static ConsoleMidiManager *s_inst = nullptr;
	if (!s_inst) {
		s_inst = new ConsoleMidiManager(QCoreApplication::instance());
	}
	return s_inst;
}

ConsoleMidiManager::ConsoleMidiManager(QObject *parent) : QObject(parent), m_platform(new PlatformData())
{
	loadFromConfig();
	initPlatformMidi();
}

ConsoleMidiManager::~ConsoleMidiManager()
{
	shutdownPlatformMidi();
	delete m_platform;
	m_platform = nullptr;
}

#ifdef __APPLE__
namespace {

QString cfStringToQString(CFStringRef str)
{
	if (!str)
		return {};
	CFIndex len = CFStringGetLength(str);
	CFIndex maxSize = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
	QByteArray buf(static_cast<int>(maxSize), '\0');
	if (CFStringGetCString(str, buf.data(), maxSize, kCFStringEncodingUTF8)) {
		return QString::fromUtf8(buf.constData());
	}
	return {};
}

QString endpointDisplayName(MIDIEndpointRef ep)
{
	CFStringRef cfName = nullptr;
	if (MIDIObjectGetStringProperty(ep, kMIDIPropertyDisplayName, &cfName) == noErr && cfName) {
		QString res = cfStringToQString(cfName);
		CFRelease(cfName);
		if (!res.isEmpty())
			return res;
	}
	if (MIDIObjectGetStringProperty(ep, kMIDIPropertyName, &cfName) == noErr && cfName) {
		QString res = cfStringToQString(cfName);
		CFRelease(cfName);
		if (!res.isEmpty())
			return res;
	}
	return QStringLiteral("MIDI Device");
}

} // namespace

void ConsoleMidiManager::initPlatformMidi()
{
	auto notifyProc = [](const MIDINotification *msg, void *refCon) {
		if (!msg || !refCon)
			return;
		if (msg->messageID == kMIDIMsgSetupChanged || msg->messageID == kMIDIMsgObjectAdded ||
		    msg->messageID == kMIDIMsgObjectRemoved) {
			auto *self = static_cast<ConsoleMidiManager *>(refCon);
			QMetaObject::invokeMethod(
				self,
				[self]() {
					self->reconnectInputs();
					emit self->devicesChanged();
				},
				Qt::QueuedConnection);
		}
	};

	OSStatus status = MIDIClientCreate(CFSTR("OBS Audio Console MIDI"), notifyProc, this, &m_platform->client);
	if (status != noErr) {
		blog(LOG_WARNING, "[obs-audio-console] MIDIClientCreate failed: %d", (int)status);
		return;
	}

	auto readProc = [](const MIDIPacketList *pktList, void *readProcRefCon, void *srcConnRefCon) {
		if (!pktList || !readProcRefCon)
			return;
		auto *self = static_cast<ConsoleMidiManager *>(readProcRefCon);
		const uintptr_t srcIdx = reinterpret_cast<uintptr_t>(srcConnRefCon);
		QString devName;
		if (srcIdx < self->m_platform->sourceNames.size()) {
			devName = self->m_platform->sourceNames[srcIdx];
		}

		const MIDIPacket *packet = &pktList->packet[0];
		for (UInt32 p = 0; p < pktList->numPackets; ++p) {
			const Byte *data = packet->data;
			UInt16 i = 0;
			while (i < packet->length) {
				const Byte statusByte = data[i];
				if ((statusByte & 0x80) == 0) {
					++i;
					continue;
				}
				const Byte msgType = statusByte & 0xF0;
				const int channel = statusByte & 0x0F;

				if (msgType == 0xB0 && i + 2 < packet->length) {
					const int cc = data[i + 1] & 0x7F;
					const int val = data[i + 2] & 0x7F;
					const float norm = static_cast<float>(val) / 127.0f;
					const bool isPress = (val >= 64);
					QMetaObject::invokeMethod(
						self,
						[self, devName, channel, cc, norm, isPress]() {
							self->handleIncomingMidi(devName,
										 MidiMessageType::ControlChange,
										 channel, cc, norm, isPress);
						},
						Qt::QueuedConnection);
					i += 3;
				} else if (msgType == 0x90 && i + 2 < packet->length) {
					const int note = data[i + 1] & 0x7F;
					const int vel = data[i + 2] & 0x7F;
					if (vel > 0) {
						const float norm = static_cast<float>(vel) / 127.0f;
						QMetaObject::invokeMethod(
							self,
							[self, devName, channel, note, norm]() {
								self->handleIncomingMidi(devName,
											 MidiMessageType::NoteOn,
											 channel, note, norm, true);
							},
							Qt::QueuedConnection);
					}
					i += 3;
				} else if (msgType == 0xE0 && i + 2 < packet->length) {
					const int lsb = data[i + 1] & 0x7F;
					const int msb = data[i + 2] & 0x7F;
					const int raw14 = (msb << 7) | lsb;
					const float norm = static_cast<float>(raw14) / 16383.0f;
					QMetaObject::invokeMethod(
						self,
						[self, devName, channel, norm]() {
							self->handleIncomingMidi(devName, MidiMessageType::PitchBend,
										 channel, 0, norm, true);
						},
						Qt::QueuedConnection);
					i += 3;
				} else if (msgType == 0x80 || msgType == 0xA0) {
					i += 3;
				} else if (msgType == 0xC0 || msgType == 0xD0) {
					i += 2;
				} else {
					++i;
				}
			}
			packet = MIDIPacketNext(packet);
		}
	};

	status = MIDIInputPortCreate(m_platform->client, CFSTR("OBS Audio Console Input"), readProc, this,
				     &m_platform->inputPort);
	if (status != noErr) {
		blog(LOG_WARNING, "[obs-audio-console] MIDIInputPortCreate failed: %d", (int)status);
		return;
	}

	reconnectInputs();
}

void ConsoleMidiManager::reconnectInputs()
{
	if (!m_platform || !m_platform->inputPort)
		return;

	for (MIDIEndpointRef ep : m_platform->connectedSources) {
		MIDIPortDisconnectSource(m_platform->inputPort, ep);
	}
	m_platform->connectedSources.clear();
	m_platform->sourceNames.clear();

	const ItemCount count = MIDIGetNumberOfSources();
	for (ItemCount i = 0; i < count; ++i) {
		MIDIEndpointRef src = MIDIGetSource(i);
		if (!src)
			continue;
		QString name = endpointDisplayName(src);
		const uintptr_t idx = m_platform->sourceNames.size();
		m_platform->sourceNames.push_back(name);
		m_platform->connectedSources.push_back(src);
		MIDIPortConnectSource(m_platform->inputPort, src, reinterpret_cast<void *>(idx));
	}
}

void ConsoleMidiManager::shutdownPlatformMidi()
{
	if (!m_platform)
		return;
	if (m_platform->inputPort) {
		for (MIDIEndpointRef ep : m_platform->connectedSources) {
			MIDIPortDisconnectSource(m_platform->inputPort, ep);
		}
		m_platform->connectedSources.clear();
		MIDIPortDispose(m_platform->inputPort);
		m_platform->inputPort = 0;
	}
	if (m_platform->client) {
		MIDIClientDispose(m_platform->client);
		m_platform->client = 0;
	}
}

QStringList ConsoleMidiManager::availableInputDevices() const
{
	QStringList list;
	if (!m_platform)
		return list;
	for (const QString &name : m_platform->sourceNames) {
		if (!list.contains(name))
			list.append(name);
	}
	return list;
}
#else
void ConsoleMidiManager::initPlatformMidi() {}
void ConsoleMidiManager::reconnectInputs() {}
void ConsoleMidiManager::shutdownPlatformMidi() {}
QStringList ConsoleMidiManager::availableInputDevices() const
{
	return {};
}
#endif

void ConsoleMidiManager::setSelectedDevice(const QString &deviceName)
{
	if (m_selectedDevice == deviceName)
		return;
	m_selectedDevice = deviceName;
	saveToConfig();
	emit devicesChanged();
}

void ConsoleMidiManager::setSelectedChannel(int channel)
{
	if (channel < -1 || channel > 15)
		channel = -1;
	if (m_selectedChannel == channel)
		return;
	m_selectedChannel = channel;
	saveToConfig();
	emit devicesChanged();
}

void ConsoleMidiManager::startLearn(const QString &sourceUuid, ConsoleMidiTarget target)
{
	m_learning = true;
	m_learnUuid = sourceUuid;
	m_learnTarget = target;
	emit learnStateChanged(true, m_learnUuid, m_learnTarget);
}

void ConsoleMidiManager::cancelLearn()
{
	if (!m_learning)
		return;
	m_learning = false;
	QString prevUuid = m_learnUuid;
	ConsoleMidiTarget prevTarget = m_learnTarget;
	m_learnUuid.clear();
	emit learnStateChanged(false, prevUuid, prevTarget);
}

bool ConsoleMidiManager::isLearningTarget(const QString &sourceUuid, ConsoleMidiTarget target) const
{
	return m_learning && m_learnUuid == sourceUuid && m_learnTarget == target;
}

std::optional<ConsoleMidiBinding> ConsoleMidiManager::bindingFor(const QString &sourceUuid,
								 ConsoleMidiTarget target) const
{
	for (const auto &b : m_bindings) {
		if (b.sourceUuid == sourceUuid && b.target == target)
			return b;
	}
	return std::nullopt;
}

void ConsoleMidiManager::clearBinding(const QString &sourceUuid, ConsoleMidiTarget target)
{
	auto it = std::remove_if(m_bindings.begin(), m_bindings.end(), [&](const ConsoleMidiBinding &b) {
		return b.sourceUuid == sourceUuid && b.target == target;
	});
	if (it != m_bindings.end()) {
		m_bindings.erase(it, m_bindings.end());
		saveToConfig();
		emit bindingsChanged();
	}
}

void ConsoleMidiManager::clearAllBindings()
{
	if (m_bindings.empty())
		return;
	m_bindings.clear();
	saveToConfig();
	emit bindingsChanged();
}

void ConsoleMidiManager::handleIncomingMidi(QString deviceName, MidiMessageType type, int channel, int number,
					    float normalized, bool isPress)
{
	if (!m_selectedDevice.isEmpty() && deviceName != m_selectedDevice) {
		return;
	}
	if (m_selectedChannel >= 0 && channel != m_selectedChannel) {
		return;
	}

	emit midiActivity();

	if (m_learning) {
		m_bindings.erase(std::remove_if(m_bindings.begin(), m_bindings.end(),
						[&](const ConsoleMidiBinding &b) {
							return (b.sourceUuid == m_learnUuid &&
								b.target == m_learnTarget) ||
							       b.matchesMessage(type, channel, number);
						}),
				 m_bindings.end());

		ConsoleMidiBinding binding;
		binding.sourceUuid = m_learnUuid;
		binding.target = m_learnTarget;
		binding.type = type;
		binding.channel = channel;
		binding.number = number;
		m_bindings.push_back(binding);

		const QString learnedUuid = m_learnUuid;
		const ConsoleMidiTarget learnedTarget = m_learnTarget;
		m_learning = false;
		m_learnUuid.clear();

		saveToConfig();
		emit learnStateChanged(false, learnedUuid, learnedTarget);
		emit bindingsChanged();
		return;
	}

	for (const auto &b : m_bindings) {
		if (!b.matchesMessage(type, channel, number))
			continue;
		const bool isButtonTarget = (b.target == ConsoleMidiTarget::Mute || b.target == ConsoleMidiTarget::Solo ||
					     b.target == ConsoleMidiTarget::Monitor ||
					     b.target == ConsoleMidiTarget::PluginOpen ||
					     b.target == ConsoleMidiTarget::PluginBypass);
		if (isButtonTarget) {
			if (isPress) {
				emit controlMappedValue(b.sourceUuid, b.target, normalized, true);
			}
		} else {
			emit controlMappedValue(b.sourceUuid, b.target, normalized, false);
		}
	}
}

void ConsoleMidiManager::loadFromConfig()
{
	m_bindings.clear();
	auto &cfg = ConsoleConfig::instance();
	m_selectedDevice = cfg.midiDevice();
	m_selectedChannel = cfg.midiChannel();

	const QJsonArray arr = cfg.midiMappings();
	for (const QJsonValue v : arr) {
		if (!v.isObject())
			continue;
		QJsonObject o = v.toObject();
		ConsoleMidiBinding b;
		b.sourceUuid = o.value("uuid").toString();
		b.target = static_cast<ConsoleMidiTarget>(o.value("target").toInt());
		b.type = static_cast<MidiMessageType>(o.value("type").toInt());
		b.channel = o.value("ch").toInt();
		b.number = o.value("num").toInt();
		if (!b.sourceUuid.isEmpty())
			m_bindings.push_back(b);
	}
}

void ConsoleMidiManager::saveToConfig()
{
	auto &cfg = ConsoleConfig::instance();
	cfg.setMidiDevice(m_selectedDevice);
	cfg.setMidiChannel(m_selectedChannel);

	QJsonArray arr;
	for (const auto &b : m_bindings) {
		QJsonObject o;
		o["uuid"] = b.sourceUuid;
		o["target"] = static_cast<int>(b.target);
		o["type"] = static_cast<int>(b.type);
		o["ch"] = b.channel;
		o["num"] = b.number;
		arr.append(o);
	}
	cfg.setMidiMappings(arr);
}
