#include "ConsoleMidi.hpp"

#include "ConsoleConfig.hpp"
#include "ConsoleMidiFeedback.hpp"
#include "ConsoleMidiInput.hpp"

#include <obs-module.h>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QMetaObject>
#include <QTimer>

#include <algorithm>
#include <chrono>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#endif

static int64_t nowMs()
{
	using namespace std::chrono;
	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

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
	MIDIPortRef outputPort = 0;
	std::vector<MIDIEndpointRef> connectedSources;
	std::vector<QString> sourceNames;           // UI thread only
	std::vector<MIDIEndpointRef> destinations; // the output beside each source, or 0
	ConsoleMidiSourceNames sharedNames; // outlives each connection; read on CoreMIDI's thread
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
	m_feedback = std::make_unique<ConsoleMidiFeedback>(
		m_bindings, [this](const ConsoleMidiBinding &b, const std::array<uint8_t, 3> &data) {
			sendToDevice(m_selectedDevice.isEmpty() ? b.device : m_selectedDevice, data.data(), data.size());
		});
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

/* A controller's input and output are separate endpoints of one entity, often with different names. */
MIDIEndpointRef destinationFor(MIDIEndpointRef source)
{
	MIDIEntityRef entity = 0;
	if (MIDIEndpointGetEntity(source, &entity) != noErr || !entity)
		return 0;
	const ItemCount sources = MIDIEntityGetNumberOfSources(entity);
	for (ItemCount i = 0; i < sources; ++i) {
		if (MIDIEntityGetSource(entity, i) == source && i < MIDIEntityGetNumberOfDestinations(entity))
			return MIDIEntityGetDestination(entity, i);
	}
	return 0;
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
		// This runs on CoreMIDI's thread: touch only the immutable name, never m_platform.
		const QString devName = srcConnRefCon ? *static_cast<const QString *>(srcConnRefCon) : QString();

		const MIDIPacket *packet = &pktList->packet[0];
		for (UInt32 p = 0; p < pktList->numPackets; ++p) {
			consoleParseMidi(packet->data, packet->length, [self, &devName](const ConsoleMidiEvent &e) {
				QMetaObject::invokeMethod(
					self,
					[self, devName, e]() {
						self->handleIncomingMidi(devName, e.type, e.channel, e.number, e.value,
									 e.press);
					},
					Qt::QueuedConnection);
			});
			packet = MIDIPacketNext(packet);
		}
	};

	status = MIDIInputPortCreate(m_platform->client, CFSTR("OBS Audio Console Input"), readProc, this,
				     &m_platform->inputPort);
	if (status != noErr) {
		blog(LOG_WARNING, "[obs-audio-console] MIDIInputPortCreate failed: %d", (int)status);
		return;
	}

	status = MIDIOutputPortCreate(m_platform->client, CFSTR("OBS Audio Console Output"), &m_platform->outputPort);
	if (status != noErr)
		blog(LOG_WARNING, "[obs-audio-console] MIDIOutputPortCreate failed: %d", (int)status);

	reconnectInputs();
}

void ConsoleMidiManager::sendToDevice(const QString &deviceName, const uint8_t *data, size_t length)
{
	if (!m_platform || !m_platform->outputPort || deviceName.isEmpty())
		return;
	for (size_t i = 0; i < m_platform->sourceNames.size(); ++i) {
		if (m_platform->sourceNames[i] != deviceName || !m_platform->destinations[i])
			continue;
		MIDIPacketList list;
		MIDIPacket *packet = MIDIPacketListInit(&list);
		if (MIDIPacketListAdd(&list, sizeof(list), packet, 0, length, data))
			MIDISend(m_platform->outputPort, m_platform->destinations[i], &list);
	}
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
	m_platform->destinations.clear();

	const ItemCount count = MIDIGetNumberOfSources();
	for (ItemCount i = 0; i < count; ++i) {
		MIDIEndpointRef src = MIDIGetSource(i);
		if (!src)
			continue;
		QString name = endpointDisplayName(src);
		m_platform->sourceNames.push_back(name);
		m_platform->connectedSources.push_back(src);
		m_platform->destinations.push_back(destinationFor(src));
		MIDIPortConnectSource(m_platform->inputPort, src,
				      const_cast<QString *>(m_platform->sharedNames.intern(name)));
	}

	// A controller that was just plugged in starts dark and may need a moment before it listens
	m_feedback->resendAll(nowMs());
	QTimer::singleShot(1000, this, [this]() { m_feedback->resendAll(nowMs()); });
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
	if (m_platform->outputPort) {
		MIDIPortDispose(m_platform->outputPort);
		m_platform->outputPort = 0;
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
void ConsoleMidiManager::sendToDevice(const QString &, const uint8_t *, size_t) {}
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
	m_feedback->resendAll(nowMs());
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
	const auto binding = bindingFor(sourceUuid, target);
	auto it = std::remove_if(m_bindings.begin(), m_bindings.end(), [&](const ConsoleMidiBinding &b) {
		return b.sourceUuid == sourceUuid && b.target == target;
	});
	if (it != m_bindings.end()) {
		unlight(*binding);
		m_bindings.erase(it, m_bindings.end());
		saveToConfig();
		emit bindingsChanged();
	}
}

void ConsoleMidiManager::clearAllBindings()
{
	if (m_bindings.empty())
		return;
	for (const auto &b : m_bindings)
		unlight(b);
	m_bindings.clear();
	saveToConfig();
	emit bindingsChanged();
}

void ConsoleMidiManager::unlight(const ConsoleMidiBinding &binding)
{
	m_feedback->turnOff(binding);
}

void ConsoleMidiManager::setControlState(const QString &sourceUuid, ConsoleMidiTarget target, bool on)
{
	m_feedback->setState(sourceUuid, target, on, nowMs());
}

void ConsoleMidiManager::clearControlStates(const QString &sourceUuid)
{
	m_feedback->clear(sourceUuid);
}

void ConsoleMidiManager::clearAllControlStates()
{
	m_feedback->clearAll();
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

	if (m_feedback->isEcho(type, channel, number, isPress, nowMs()))
		return;

	emit midiActivity();

	const bool noteReleased = type == MidiMessageType::NoteOn && !isPress;
	if (m_learning) {
		if (noteReleased)
			return;
		if (const auto old = bindingFor(m_learnUuid, m_learnTarget))
			unlight(*old);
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
		binding.device = deviceName;
		m_bindings.push_back(binding);
		m_feedback->resend(binding, nowMs());

		const QString learnedUuid = m_learnUuid;
		const ConsoleMidiTarget learnedTarget = m_learnTarget;
		m_learning = false;
		m_learnUuid.clear();

		saveToConfig();
		emit learnStateChanged(false, learnedUuid, learnedTarget);
		emit bindingsChanged();
		return;
	}

	for (auto &b : m_bindings) {
		if (!b.matchesMessage(type, channel, number))
			continue;
		if (b.device.isEmpty())
			b.device = deviceName; // mapped before devices were remembered
		if (b.isButton()) {
			if (isPress) {
				emit controlMappedValue(b.sourceUuid, b.target, normalized, true);
			} else {
				// Momentary buttons turn their own light off when released
				m_feedback->resend(b, nowMs());
			}
		} else if (!noteReleased) {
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
		b.device = o.value("dev").toString();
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
		if (!b.device.isEmpty())
			o["dev"] = b.device;
		arr.append(o);
	}
	cfg.setMidiMappings(arr);
}
