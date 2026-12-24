#include "ConsoleConfig.hpp"

#include <obs.hpp>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/config-file.h>
#include <util/platform.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStringList>

#include <algorithm>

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
	if (!obs_current_module())
		return {};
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

	opts.visibleBusTracks = static_cast<uint32_t>(m_root.value("visibleBusTracks").toInt(0)) & 0x3Eu;
	return opts;
}

void ConsoleConfig::setOptions(const ConsoleOptions &opts)
{
	m_root["density"] = static_cast<int>(opts.density);
	m_root["meterStyle"] = static_cast<int>(opts.meterStyle);
	m_root["accent"] = static_cast<int>(opts.accent);
	m_root["visibleBusTracks"] = static_cast<int>(opts.visibleBusTracks & 0x3Eu);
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

float ConsoleConfig::mainDeflection() const
{
	return std::clamp(static_cast<float>(m_root.value("mainDeflection").toDouble(1.0)), 0.0f, 1.0f);
}

float ConsoleConfig::mainBalance() const
{
	return std::clamp(static_cast<float>(m_root.value("mainBalance").toDouble(0.5)), 0.0f, 1.0f);
}

void ConsoleConfig::setMain(float deflection, float balance)
{
	m_root["mainDeflection"] = deflection;
	m_root["mainBalance"] = balance;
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

QString ConsoleConfig::busTrackName(int trackIdx) const
{
	const int trackNum = std::clamp(trackIdx, 0, MAX_AUDIO_MIXES - 1) + 1;
	// 1. Prefer the track name set in OBS Settings -> Output -> Audio
	if (config_t *prof = obs_frontend_get_profile_config()) {
		const QByteArray key = QStringLiteral("Track%1Name").arg(trackNum).toUtf8();
		const char *obsName = config_get_string(prof, "AdvOut", key.constData());
		if (obsName && *obsName) {
			const QString trimmed = QString::fromUtf8(obsName).trimmed();
			if (!trimmed.isEmpty())
				return trimmed;
		}
	}
	// 2. Fall back to ConsoleConfig override
	const QJsonObject names = m_root.value("busTrackNames").toObject();
	const QString saved = names.value(QString::number(trackIdx)).toString().trimmed();
	if (!saved.isEmpty())
		return saved;
	return (trackIdx == 0) ? QStringLiteral("Main Out") : QStringLiteral("Track %1").arg(trackNum);
}

void ConsoleConfig::setBusTrackName(int trackIdx, const QString &name)
{
	const int trackNum = std::clamp(trackIdx, 0, MAX_AUDIO_MIXES - 1) + 1;
	const QString trimmed = name.trimmed();

	// Sync back to OBS Settings (AdvOut/TrackNName) so OBS Settings & Audio Console stay aligned
	if (config_t *prof = obs_frontend_get_profile_config()) {
		const QByteArray key = QStringLiteral("Track%1Name").arg(trackNum).toUtf8();
		config_set_string(prof, "AdvOut", key.constData(), trimmed.toUtf8().constData());
		config_save_safe(prof, "tmp", nullptr);
	}

	QJsonObject names = m_root.value("busTrackNames").toObject();
	if (trimmed.isEmpty())
		names.remove(QString::number(trackIdx));
	else
		names[QString::number(trackIdx)] = trimmed;
	m_root["busTrackNames"] = names;
	save();
}

ConsoleConfig::ObsTrackInfo ConsoleConfig::obsTrackInfo(int trackIdx) const
{
	ObsTrackInfo info;
	const int clamped = std::clamp(trackIdx, 0, MAX_AUDIO_MIXES - 1);
	const int trackNum = clamped + 1;
	info.trackNumber = trackNum;
	info.name = busTrackName(clamped);

	if (config_t *prof = obs_frontend_get_profile_config()) {
		const char *mode = config_get_string(prof, "Output", "Mode");
		info.isAdvancedMode = (mode && QString::fromUtf8(mode).compare("Advanced", Qt::CaseInsensitive) == 0);

		const QByteArray nameKey = QStringLiteral("Track%1Name").arg(trackNum).toUtf8();
		const char *obsName = config_get_string(prof, "AdvOut", nameKey.constData());
		if (obsName && *obsName)
			info.obsName = QString::fromUtf8(obsName).trimmed();

		if (info.isAdvancedMode) {
			int streamIdx = static_cast<int>(config_get_int(prof, "AdvOut", "TrackIndex"));
			if (streamIdx < 1 || streamIdx > MAX_AUDIO_MIXES)
				streamIdx = 1;
			info.isStreamTrack = (streamIdx == trackNum);

			bool vodOn = config_get_bool(prof, "AdvOut", "VodTrackEnabled");
			int vodIdx = static_cast<int>(config_get_int(prof, "AdvOut", "VodTrackIndex"));
			if (vodIdx < 1 || vodIdx > MAX_AUDIO_MIXES)
				vodIdx = 2;
			info.isVodTrack = vodOn && (vodIdx == trackNum);

			uint32_t recTracks = static_cast<uint32_t>(config_get_int(prof, "AdvOut", "RecTracks"));
			if (recTracks == 0)
				recTracks = 1u;
			info.isRecordingTrack = (recTracks & (1u << clamped)) != 0;

			const QByteArray brKey = QStringLiteral("Track%1Bitrate").arg(trackNum).toUtf8();
			int br = static_cast<int>(config_get_uint(prof, "AdvOut", brKey.constData()));
			info.bitrateKbps = (br > 0) ? br : 160;
		} else {
			info.isStreamTrack = (trackNum == 1);
			bool vodOn = config_get_bool(prof, "SimpleOutput", "VodTrackEnabled");
			info.isVodTrack = vodOn && (trackNum == 2);

			uint32_t recTracks = static_cast<uint32_t>(config_get_int(prof, "SimpleOutput", "RecTracks"));
			if (recTracks == 0)
				recTracks = 1u;
			info.isRecordingTrack = (recTracks & (1u << clamped)) != 0;

			int br = static_cast<int>(config_get_uint(prof, "SimpleOutput", "ABitrate"));
			info.bitrateKbps = (br > 0) ? br : 160;
		}

		int sr = static_cast<int>(config_get_uint(prof, "Audio", "SampleRate"));
		info.sampleRateHz = (sr > 0) ? sr : 48000;

		const char *ch = config_get_string(prof, "Audio", "ChannelSetup");
		info.channelSetup = (ch && *ch) ? QString::fromUtf8(ch) : QStringLiteral("Stereo");
	} else {
		info.isStreamTrack = (trackNum == 1);
		info.channelSetup = QStringLiteral("Stereo");
	}

	// Collect routed audio sources
	struct RouteCtx {
		uint32_t bit;
		QStringList *list;
	} ctx{1u << clamped, &info.routedSources};

	obs_enum_sources(
		[](void *param, obs_source_t *src) {
			if (!src || (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0)
				return true;
			auto *c = static_cast<RouteCtx *>(param);
			if (obs_source_get_audio_mixers(src) & c->bit) {
				const char *n = obs_source_get_name(src);
				if (n && *n)
					c->list->append(QString::fromUtf8(n));
			}
			return true;
		},
		&ctx);

	info.routedSources.sort(Qt::CaseInsensitive);
	return info;
}

QString ConsoleConfig::obsTrackTooltipHtml(int trackIdx, bool busMuted) const
{
	const ObsTrackInfo info = obsTrackInfo(trackIdx);
	const QColor col = (trackIdx == 0) ? consoleScribbleColor(5) : busTrackColor(trackIdx);

	QStringList roles;
	if (info.isStreamTrack)
		roles << QStringLiteral("<span style='color:#38bdf8;'><b>Stream</b></span>");
	if (info.isVodTrack)
		roles << QStringLiteral("<span style='color:#a855f7;'><b>VOD</b></span>");
	if (info.isRecordingTrack)
		roles << QStringLiteral("<span style='color:#22c55e;'><b>Recording</b></span>");
	const QString rolesStr = roles.isEmpty()
					 ? QStringLiteral("<span style='color:#8c95a6;'>Not assigned in Output Settings</span>")
					 : roles.join(QStringLiteral(" &middot; "));

	const QString srStr = (info.sampleRateHz % 1000 == 0)
				      ? QStringLiteral("%1 kHz").arg(info.sampleRateHz / 1000)
				      : QStringLiteral("%1 kHz").arg(info.sampleRateHz / 1000.0, 0, 'f', 1);

	QString sourcesHtml;
	if (info.routedSources.isEmpty()) {
		sourcesHtml = QStringLiteral("<span style='color:#8c95a6;'>None</span>");
	} else {
		QStringList escaped;
		const int limit = std::min<int>(info.routedSources.size(), 8);
		for (int i = 0; i < limit; ++i)
			escaped << info.routedSources[i].toHtmlEscaped();
		if (info.routedSources.size() > limit)
			escaped << QStringLiteral("+%1 more").arg(info.routedSources.size() - limit);
		sourcesHtml = escaped.join(QStringLiteral(", "));
	}

	QString html;
	html += QStringLiteral("<div style='min-width:210px;'>");
	html += QStringLiteral("<div style='font-size:12px; margin-bottom:4px;'>"
			       "<span style='color:%1;'>&#9632;</span> <b>Track %2 &mdash; %3</b></div>")
			.arg(col.name())
			.arg(info.trackNumber)
			.arg(info.name.toHtmlEscaped());
	html += QStringLiteral("<div style='margin-bottom:3px;'><b>Outputs:</b> %1</div>").arg(rolesStr);
	html += QStringLiteral("<div style='margin-bottom:3px;'><b>Format:</b> %1 kbps &middot; %2 &middot; %3 (%4)</div>")
			.arg(info.bitrateKbps)
			.arg(srStr)
			.arg(info.channelSetup.toHtmlEscaped())
			.arg(info.isAdvancedMode ? QStringLiteral("Advanced") : QStringLiteral("Simple"));
	html += QStringLiteral("<div style='margin-bottom:2px;'><b>Sources (%1):</b> %2</div>")
			.arg(info.routedSources.size())
			.arg(sourcesHtml);
	if (busMuted) {
		html += QStringLiteral("<div style='color:#ef4444; margin-top:3px;'><b>Status: Bus Muted</b></div>");
	}
	html += QStringLiteral("</div>");
	return html;
}

QColor ConsoleConfig::busTrackColor(int trackIdx) const
{
	const QJsonObject colors = m_root.value("busTrackColors").toObject();
	const QString hex = colors.value(QString::number(trackIdx)).toString();
	if (!hex.isEmpty()) {
		QColor parsed(hex);
		if (parsed.isValid())
			return parsed;
	}
	// Distinct studio default swatches for Tracks 2-6
	static const int kDefaultPaletteIdx[5] = {1, 3, 10, 7, 9}; // Cyan, Emerald, Purple, Orange, Rose
	int i = std::clamp(trackIdx - 1, 0, 4);
	return consoleScribbleColor(kDefaultPaletteIdx[i]);
}

void ConsoleConfig::setBusTrackColor(int trackIdx, const QColor &color)
{
	if (!color.isValid())
		return;
	QJsonObject colors = m_root.value("busTrackColors").toObject();
	colors[QString::number(trackIdx)] = color.name();
	m_root["busTrackColors"] = colors;
	save();
}
