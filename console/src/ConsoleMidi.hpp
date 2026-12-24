#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>
#include <vector>

class ConsoleMidiFeedback;

enum class MidiMessageType : int {
	ControlChange = 0, // 0xB0 (7-bit CC 0..127)
	NoteOn = 1,        // 0x90 (trigger on velocity > 0)
	PitchBend = 2,     // 0xE0 (14-bit fader 0..16383)
};

enum class ConsoleMidiTarget : int {
	Fader = 0,
	Pan = 1,
	Mute = 2,
	Solo = 3,
	Monitor = 4,
	PluginOpen = 5,
	PluginBypass = 6,
};

struct ConsoleMidiBinding {
	QString sourceUuid;
	ConsoleMidiTarget target = ConsoleMidiTarget::Fader;
	MidiMessageType type = MidiMessageType::ControlChange;
	int channel = 0; // 0..15 (displayed as Ch 1..16)
	int number = 0;  // CC or Note number (0 for PitchBend)

	QString device; // where it was learned; lights are sent there when no device is selected

	bool isButton() const { return target != ConsoleMidiTarget::Fader && target != ConsoleMidiTarget::Pan; }
	QString displayLabel() const;
	bool matchesMessage(MidiMessageType t, int ch, int num) const;
};

/* CoreMIDI manager + MIDI Learn state for obs-audio-console. */
class ConsoleMidiManager : public QObject {
	Q_OBJECT

public:
	static ConsoleMidiManager *instance();

	~ConsoleMidiManager() override;

	QStringList availableInputDevices() const;
	QString selectedDevice() const { return m_selectedDevice; }
	void setSelectedDevice(const QString &deviceName);
	int selectedChannel() const { return m_selectedChannel; } // -1 = All, 0..15 = Ch 1..16
	void setSelectedChannel(int channel);

	void startLearn(const QString &sourceUuid, ConsoleMidiTarget target);
	void cancelLearn();
	bool isLearning() const { return m_learning; }
	bool isLearningTarget(const QString &sourceUuid, ConsoleMidiTarget target) const;

	std::optional<ConsoleMidiBinding> bindingFor(const QString &sourceUuid, ConsoleMidiTarget target) const;
	void clearBinding(const QString &sourceUuid, ConsoleMidiTarget target);
	void clearAllBindings();
	int bindingCount() const { return static_cast<int>(m_bindings.size()); }

	/* Shows a button's state on the controller it is mapped to. */
	void setControlState(const QString &sourceUuid, ConsoleMidiTarget target, bool on);
	void clearControlStates(const QString &sourceUuid);
	void clearAllControlStates();

	static QString targetName(ConsoleMidiTarget target);

signals:
	void midiActivity();
	void devicesChanged();
	void learnStateChanged(bool learning, QString sourceUuid, ConsoleMidiTarget target);
	void bindingsChanged();
	void controlMappedValue(QString sourceUuid, ConsoleMidiTarget target, float normalizedValue, bool isTrigger);

private:
	explicit ConsoleMidiManager(QObject *parent = nullptr);

	void initPlatformMidi();
	void shutdownPlatformMidi();
	void reconnectInputs();
	void sendToDevice(const QString &deviceName, const uint8_t *data, size_t length);
	void unlight(const ConsoleMidiBinding &binding);

	void handleIncomingMidi(QString deviceName, MidiMessageType type, int channel, int number, float normalized,
				bool isPress);

	void loadFromConfig();
	void saveToConfig();

	QString m_selectedDevice;
	int m_selectedChannel = -1;
	std::vector<ConsoleMidiBinding> m_bindings;
	std::unique_ptr<ConsoleMidiFeedback> m_feedback;

	bool m_learning = false;
	QString m_learnUuid;
	ConsoleMidiTarget m_learnTarget = ConsoleMidiTarget::Fader;

	struct PlatformData;
	PlatformData *m_platform = nullptr;
};
