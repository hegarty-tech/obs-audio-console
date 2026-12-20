#include "ConsoleConfig.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>

ConsoleConfig &ConsoleConfig::instance()
{
	static ConsoleConfig s_cfg;
	if (!s_cfg.m_loaded) {
		s_cfg.load();
	}
	return s_cfg;
}

QString ConsoleConfig::configFilePath() const
{
	char *path = obs_module_config_path("config.json");
	if (!path)
		return {};
	QString res = QString::fromUtf8(path);
	bfree(path);
	return res;
}

void ConsoleConfig::load()
{
	m_loaded = true;
	const QString path = configFilePath();
	if (path.isEmpty())
		return;

	QFile f(path);
	if (!f.open(QIODevice::ReadOnly))
		return;

	QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	if (doc.isObject()) {
		m_root = doc.object();
	}
}

void ConsoleConfig::save()
{
	const QString path = configFilePath();
	if (path.isEmpty())
		return;

	QFileInfo fi(path);
	QDir().mkpath(fi.absolutePath());

	QFile f(path);
	if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write(QJsonDocument(m_root).toJson(QJsonDocument::Indented));
	}
}

ConsoleOptions ConsoleConfig::options() const
{
	ConsoleOptions opts;
	int dens = m_root.value("density").toInt(static_cast<int>(ConsoleDensity::Standard));
	opts.density = (dens == static_cast<int>(ConsoleDensity::Compact)) ? ConsoleDensity::Compact
									   : ConsoleDensity::Standard;

	int ms = m_root.value("meterStyle").toInt(static_cast<int>(ConsoleMeterStyle::SegmentedLED));
	opts.meterStyle = (ms == static_cast<int>(ConsoleMeterStyle::Smooth)) ? ConsoleMeterStyle::Smooth
									      : ConsoleMeterStyle::SegmentedLED;

	int acc = m_root.value("accent").toInt(static_cast<int>(ConsoleAccent::Blue));
	if (acc == static_cast<int>(ConsoleAccent::Amber))
		opts.accent = ConsoleAccent::Amber;
	else if (acc == static_cast<int>(ConsoleAccent::Emerald))
		opts.accent = ConsoleAccent::Emerald;
	else
		opts.accent = ConsoleAccent::Blue;
	return opts;
}

void ConsoleConfig::setOptions(const ConsoleOptions &opts)
{
	m_root["density"] = static_cast<int>(opts.density);
	m_root["meterStyle"] = static_cast<int>(opts.meterStyle);
	m_root["accent"] = static_cast<int>(opts.accent);
	save();
}

std::vector<QString> ConsoleConfig::trackOrder() const
{
	std::vector<QString> res;
	const QJsonArray arr = m_root.value("trackOrder").toArray();
	for (const QJsonValue v : arr) {
		QString s = v.toString();
		if (!s.isEmpty())
			res.push_back(s);
	}
	return res;
}

void ConsoleConfig::setTrackOrder(const std::vector<QString> &order)
{
	QJsonArray arr;
	for (const QString &u : order)
		arr.append(u);
	m_root["trackOrder"] = arr;
	save();
}

QString ConsoleConfig::midiDevice() const
{
	return m_root.value("midiDevice").toString();
}

void ConsoleConfig::setMidiDevice(const QString &dev)
{
	m_root["midiDevice"] = dev;
	save();
}

int ConsoleConfig::midiChannel() const
{
	int ch = m_root.value("midiChannel").toInt(-1);
	return (ch >= -1 && ch <= 15) ? ch : -1;
}

void ConsoleConfig::setMidiChannel(int ch)
{
	m_root["midiChannel"] = (ch >= -1 && ch <= 15) ? ch : -1;
	save();
}

QJsonArray ConsoleConfig::midiMappings() const
{
	return m_root.value("midiMappings").toArray();
}

void ConsoleConfig::setMidiMappings(const QJsonArray &arr)
{
	m_root["midiMappings"] = arr;
	save();
}

bool ConsoleConfig::showInactive() const
{
	return m_root.value("showInactive").toBool(false);
}

void ConsoleConfig::setShowInactive(bool show)
{
	m_root["showInactive"] = show;
	save();
}
