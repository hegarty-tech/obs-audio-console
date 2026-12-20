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

	QString midiDevice() const;
	void setMidiDevice(const QString &dev);

	int midiChannel() const;
	void setMidiChannel(int ch);

	QJsonArray midiMappings() const;
	void setMidiMappings(const QJsonArray &arr);

	bool showInactive() const;
	void setShowInactive(bool show);

private:
	ConsoleConfig() = default;
	QString configFilePath() const;

	QJsonObject m_root;
	bool m_loaded = false;
};
