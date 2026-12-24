#pragma once

#include <ConsoleTheme.hpp>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <vector>

/* Persistent JSON config stored at obs_module_config_path("config.json"). */
class ConsoleConfig {
public:
	static ConsoleConfig &instance();

	void load();
	void save();

	ConsoleOptions options() const;
	void setOptions(const ConsoleOptions &opts);

	std::vector<QString> trackOrder() const;
	void setTrackOrder(const std::vector<QString> &order);

	/* Main fader position and pan, both 0..1. */
	float mainDeflection() const;
	float mainBalance() const;
	void setMain(float deflection, float balance);

	QString midiDevice() const;
	void setMidiDevice(const QString &dev);

	int midiChannel() const;
	void setMidiChannel(int ch);

	QJsonArray midiMappings() const;
	void setMidiMappings(const QJsonArray &arr);

	bool showInactive() const;
	void setShowInactive(bool show);

	QString busTrackName(int trackIdx) const;
	void setBusTrackName(int trackIdx, const QString &name);

	QColor busTrackColor(int trackIdx) const;
	void setBusTrackColor(int trackIdx, const QColor &color);

	/* Live OBS Settings info for Tracks 1-6 (trackIdx 0..5). */
	struct ObsTrackInfo {
		int trackNumber = 1; // 1..6
		QString name;        // From OBS Settings (AdvOut/TrackNName), ConsoleConfig, or default
		QString obsName;     // Raw name from OBS Settings (may be empty)
		bool isAdvancedMode = false;
		bool isStreamTrack = false;
		bool isVodTrack = false;
		bool isRecordingTrack = false;
		int bitrateKbps = 160;
		int sampleRateHz = 48000;
		QString channelSetup;
		QStringList routedSources;
	};

	ObsTrackInfo obsTrackInfo(int trackIdx) const;
	QString obsTrackTooltipHtml(int trackIdx, bool busMuted = false) const;

private:
	ConsoleConfig() = default;
	QString configFilePath() const;

	QJsonObject m_root;
	bool m_loaded = false;
};
