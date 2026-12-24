#include "ConsoleWidgets.hpp"

#include "ConsoleConfig.hpp"
#include "ConsoleLabelStyle.hpp"
#include "ConsoleMidi.hpp"

#include <util/platform.h>

#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QFontDatabase>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QMutexLocker>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kMinDb = -60.0f;

QFont monoFont(qreal ptSize, QFont::Weight weight = QFont::Normal)
{
	QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	f.setPointSizeF(ptSize);
	f.setWeight(weight);
	return f;
}

QFont uiFont(qreal ptSize, QFont::Weight weight = QFont::Normal)
{
	QFont f;
	f.setPointSizeF(ptSize);
	f.setWeight(weight);
	return f;
}

/* Segmented option pill used inside ConsoleOptionsPopup (subclasses QAbstractButton
 * so third-party QPushButton QSS rules cannot interfere). */
class ConsolePopupOptionButton : public QAbstractButton {
public:
	explicit ConsolePopupOptionButton(const QString &label, QWidget *parent = nullptr) : QAbstractButton(parent)
	{
		setText(label);
		setCheckable(true);
		setCursor(Qt::PointingHandCursor);
		setAttribute(Qt::WA_Hover);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	}

	QSize sizeHint() const override { return QSize(56, 24); }
	QSize minimumSizeHint() const override { return QSize(44, 24); }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);

		QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
		if (isChecked()) {
			p.setPen(Qt::NoPen);
			p.setBrush(QColor("#2b313d"));
			p.drawRoundedRect(r, 4.0, 4.0);
			p.setPen(QColor(255, 255, 255, 22));
			p.drawLine(QPointF(r.left() + 3, r.top() + 0.5), QPointF(r.right() - 3, r.top() + 0.5));
		} else if (underMouse()) {
			p.setPen(Qt::NoPen);
			p.setBrush(QColor(255, 255, 255, 14));
			p.drawRoundedRect(r, 4.0, 4.0);
		}

		p.setFont(uiFont(10.5, isChecked() ? QFont::DemiBold : QFont::Medium));
		p.setPen(isChecked() ? QColor("#edf0f5") : (underMouse() ? QColor("#d0d6e0") : QColor("#7c8594")));
		p.drawText(rect(), Qt::AlignCenter, text());
	}
};

} // namespace

/* ============================================================================
 * ConsolePanKnob
 * ========================================================================== */

ConsolePanKnob::ConsolePanKnob(QWidget *parent) : QWidget(parent)
{
	setCursor(Qt::SizeVerCursor);
	setToolTip(tr("Drag vertically to pan (Shift = fine) · Double-click to center"));
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ConsolePanKnob::setBalance(float bal, bool emitSignal)
{
	bal = std::clamp(bal, 0.0f, 1.0f);
	if (std::abs(bal - 0.5f) < 0.015f)
		bal = 0.5f;
	if (std::abs(bal - m_balance) < 0.0005f)
		return;
	m_balance = bal;
	update();
	if (emitSignal)
		emit balanceChanged(m_balance);
}

void ConsolePanKnob::setAccentColor(const QColor &color)
{
	m_accent = color;
	update();
}

void ConsolePanKnob::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const int knobSize = 26;
	const int metaW = 28;
	const int gap = 6;
	const int totalW = metaW + gap + knobSize;
	const int startX = std::max(2, (width() - totalW) / 2);
	const int cy = height() / 2;

	// Left stacked PAN + value
	QRectF labelRect(startX, cy - 11, metaW, 10);
	p.setFont(uiFont(7.5, QFont::Bold));
	p.setPen(QColor("#5e6675"));
	p.drawText(labelRect, Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("PAN"));

	const float pan = (m_balance - 0.5f) * 2.0f; // -1..+1
	QString valText;
	if (std::abs(pan) < 0.02f) {
		valText = QStringLiteral("C");
	} else {
		int pct = std::clamp(static_cast<int>(std::round(std::abs(pan) * 100.0f)), 1, 100);
		valText = (pan < 0.0f ? QStringLiteral("L%1") : QStringLiteral("R%1")).arg(pct);
	}

	QRectF valRect(startX, cy + 1, metaW, 10);
	p.setFont(monoFont(8.5, QFont::Medium));
	p.setPen(QColor("#b2bac7"));
	p.drawText(valRect, Qt::AlignRight | Qt::AlignVCenter, valText);

	// Right rotary knob
	const qreal kcx = startX + metaW + gap + knobSize / 2.0;
	const qreal kcy = cy;
	const qreal arcR = 11.5;
	QRectF arcRect(kcx - arcR, kcy - arcR, arcR * 2.0, arcR * 2.0);

	// Background track arc (-135 deg to +135 deg from 12 o'clock)
	// Qt angles: 0 = 3 o'clock, positive = CCW. 12 o'clock = 90 deg.
	// -135 from 12 o'clock = 225 deg; span = -270 deg (CW to -45 deg).
	QPen trackPen(QColor("#262c36"), 2.0, Qt::SolidLine, Qt::RoundCap);
	p.setPen(trackPen);
	p.drawArc(arcRect, 225 * 16, -270 * 16);

	// Active pan arc from 12 o'clock (90 deg)
	if (std::abs(pan) > 0.02f) {
		QPen accentPen(m_accent, 2.2, Qt::SolidLine, Qt::RoundCap);
		p.setPen(accentPen);
		int span = static_cast<int>(std::round(-pan * 135.0f * 16.0f));
		p.drawArc(arcRect, 90 * 16, span);
	}

	// Metallic knob body
	const qreal bodyR = 8.8;
	QLinearGradient bodyGrad(kcx, kcy - bodyR, kcx, kcy + bodyR);
	bodyGrad.setColorAt(0.0, QColor("#4b5362"));
	bodyGrad.setColorAt(0.55, QColor("#2c313b"));
	bodyGrad.setColorAt(1.0, QColor("#1e222a"));

	p.setPen(QPen(QColor("#101216"), 1.0));
	p.setBrush(bodyGrad);
	p.drawEllipse(QPointF(kcx, kcy), bodyR, bodyR);

	// Indicator needle
	const qreal angleDeg = pan * 135.0;
	const qreal rad = (angleDeg - 90.0) * M_PI / 180.0;
	QPointF tip(kcx + 6.8 * std::cos(rad), kcy + 6.8 * std::sin(rad));
	p.setPen(QPen(QColor("#eef2f7"), 1.6, Qt::SolidLine, Qt::RoundCap));
	p.drawLine(QPointF(kcx, kcy), tip);

	if (m_midiLearning) {
		p.setPen(QPen(QColor("#facc15"), 1.6));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0), 4.0, 4.0);
	}
}

void ConsolePanKnob::mousePressEvent(QMouseEvent *event)
{
	if (m_readOnly || event->button() != Qt::LeftButton) {
		QWidget::mousePressEvent(event);
		return;
	}
	m_dragging = true;
	m_dragStartY = event->position().y();
	m_dragStartBalance = m_balance;
	event->accept();
}

void ConsolePanKnob::mouseMoveEvent(QMouseEvent *event)
{
	if (!m_dragging) {
		QWidget::mouseMoveEvent(event);
		return;
	}
	const qreal dy = m_dragStartY - event->position().y();
	const float sens = (event->modifiers() & Qt::ShiftModifier) ? 0.0015f : 0.006f;
	setBalance(m_dragStartBalance + static_cast<float>(dy) * sens, true);
	event->accept();
}

void ConsolePanKnob::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_dragging && event->button() == Qt::LeftButton) {
		m_dragging = false;
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void ConsolePanKnob::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (m_readOnly || event->button() != Qt::LeftButton) {
		QWidget::mouseDoubleClickEvent(event);
		return;
	}
	setBalance(0.5f, true);
	event->accept();
}

/* ============================================================================
 * ConsoleFader
 * ========================================================================== */

ConsoleFader::ConsoleFader(obs_fader_t *fader, QWidget *parent)
	: QWidget(parent),
	  m_fader(fader),
	  m_interactive(fader != nullptr)
{
	setCursor(m_interactive ? Qt::SizeVerCursor : Qt::ArrowCursor);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	if (m_fader) {
		m_deflection = obs_fader_get_deflection(m_fader);
	} else {
		m_deflection = 1.0f;
	}
	setToolTip(tr("Drag fader (Shift = fine) · Double-click = 0.0 dB · Right-click for MIDI Learn"));
}

void ConsoleFader::setInteractive(bool interactive)
{
	m_interactive = interactive;
	setCursor((m_interactive && !m_locked) ? Qt::SizeVerCursor : Qt::ArrowCursor);
}

void ConsoleFader::setDeflection(float def)
{
	def = std::clamp(def, 0.0f, 1.0f);
	if (std::abs(def - m_deflection) < 0.0002f)
		return;
	m_deflection = def;
	update();
}

void ConsoleFader::setMasterStyle(bool master)
{
	m_masterStyle = master;
	update();
}

void ConsoleFader::setCompact(bool compact)
{
	if (m_compact == compact)
		return;
	m_compact = compact;
	updateGeometry();
	update();
}

void ConsoleFader::setLocked(bool locked)
{
	m_locked = locked;
	setCursor((m_interactive && !m_locked) ? Qt::SizeVerCursor : Qt::ArrowCursor);
	update();
}

qreal ConsoleFader::deflectionToY(float def) const
{
	const qreal pad = (height() < 125) ? 14.0 : 18.0;
	const qreal usable = std::max<qreal>(10.0, height() - pad * 2.0);
	return pad + (1.0 - std::clamp(def, 0.0f, 1.0f)) * usable;
}

float ConsoleFader::yToDeflection(qreal y) const
{
	const qreal pad = (height() < 125) ? 14.0 : 18.0;
	const qreal usable = std::max<qreal>(10.0, height() - pad * 2.0);
	return std::clamp(static_cast<float>(1.0 - (y - pad) / usable), 0.0f, 1.0f);
}

float ConsoleFader::dbToDeflection(float db) const
{
	if (db <= -60.0f)
		return 0.0f;
	if (db >= 0.0f)
		return 1.0f;
	// Match OBS_FADER_LOG curve: log10(1 - d) / -... approximated cleanly via obs_fader formula:
	// OBS_FADER_LOG: db = -log10(1.0) ... exact OBS formula: def = 1 - pow(10, db / 20) ... wait:
	// In libobs obs-audio-controls.c, LOG_RANGE_DB = 96.0, LOG_OFFSET_DB = 6.0:
	// log_db_to_def(db): (1.0 - log10(-db + 6.0) / log10(96.0 + 6.0)) ... let's compute exact!
	constexpr double kLogRangeDb = 96.0;
	constexpr double kLogOffsetDb = 6.0;
	const double def = -(std::log10(-static_cast<double>(db) + kLogOffsetDb) - std::log10(kLogOffsetDb)) /
				   (std::log10(kLogRangeDb + kLogOffsetDb) - std::log10(kLogOffsetDb)) +
			   1.0;
	return std::clamp(static_cast<float>(def), 0.0f, 1.0f);
}

void ConsoleFader::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const int faderColW = m_compact ? 24 : 28;
	const qreal trackX = faderColW / 2.0;
	const qreal padTop = 10.0;
	const qreal padBot = 10.0;

	// Recessed fader track slot
	QRectF trackRect(trackX - 2.5, padTop, 5.0, std::max<qreal>(10.0, height() - padTop - padBot));
	p.setPen(QPen(QColor(255, 255, 255, 16), 1.0));
	p.setBrush(QColor("#0a0c0f"));
	p.drawRoundedRect(trackRect, 2.5, 2.5);

	// Unity (0 dB) horizontal hairline
	const qreal unityY = deflectionToY(1.0f);
	p.setPen(QPen(QColor(255, 255, 255, 56), 1.0));
	p.drawLine(QPointF(2.0, unityY), QPointF(faderColW - 2.0, unityY));

	// Engraved dB scale on the right side
	struct Tick {
		const char *label;
		float db;
		bool unity;
		bool minor;
	};
	static constexpr Tick kTicks[] = {
		{"0", 0.0f, true, false},    {"5", -5.0f, false, true},   {"10", -10.0f, false, false},
		{"20", -20.0f, false, false}, {"40", -40.0f, false, true}, {"∞", -60.0f, false, false},
	};

	const bool hideMinor = (height() < 125);
	const int scaleX = faderColW + 1;
	const int scaleW = width() - scaleX;
	for (const auto &t : kTicks) {
		if (hideMinor && t.minor)
			continue;
		const qreal ty = deflectionToY(dbToDeflection(t.db));
		p.setFont(monoFont(m_compact ? 7.0 : 7.5, t.unity ? QFont::Bold : QFont::Normal));
		p.setPen(t.unity ? QColor("#a9b3c4") : QColor("#5b6372"));
		QRectF tr(scaleX, ty - 6.0, scaleW, 12.0);
		p.drawText(tr, Qt::AlignCenter, QString::fromUtf8(t.label));
	}

	// Sculpted beveled fader cap
	const qreal capW = m_compact ? 20.0 : 22.0;
	const qreal capH = (height() < 125) ? 24.0 : 32.0;
	const qreal capY = deflectionToY(m_deflection);
	QRectF capRect(trackX - capW / 2.0, capY - capH / 2.0, capW, capH);

	// Drop shadow
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0, 0, 0, 140));
	p.drawRoundedRect(capRect.translated(0.0, 3.0), 3.0, 3.0);

	// Metallic or crimson concave gradient
	QLinearGradient capGrad(capRect.topLeft(), capRect.bottomLeft());
	if (m_masterStyle) {
		capGrad.setColorAt(0.00, QColor("#c27878"));
		capGrad.setColorAt(0.14, QColor("#9a4e4e"));
		capGrad.setColorAt(0.45, QColor("#6e3232"));
		capGrad.setColorAt(0.50, QColor("#522222"));
		capGrad.setColorAt(0.55, QColor("#6e3232"));
		capGrad.setColorAt(0.86, QColor("#944848"));
		capGrad.setColorAt(1.00, QColor("#b56969"));
	} else {
		capGrad.setColorAt(0.00, QColor("#7c8492"));
		capGrad.setColorAt(0.14, QColor("#5b626e"));
		capGrad.setColorAt(0.45, QColor("#3a404a"));
		capGrad.setColorAt(0.50, QColor("#2a2f38"));
		capGrad.setColorAt(0.55, QColor("#3a404a"));
		capGrad.setColorAt(0.86, QColor("#59606c"));
		capGrad.setColorAt(1.00, QColor("#717987"));
	}

	p.setPen(QPen(QColor("#15181e"), 1.0));
	p.setBrush(capGrad);
	p.drawRoundedRect(capRect, 3.0, 3.0);

	// Top inner specular highlight
	p.setPen(QPen(QColor(255, 255, 255, 85), 1.0));
	p.drawLine(QPointF(capRect.left() + 2.0, capRect.top() + 1.0),
		   QPointF(capRect.right() - 2.0, capRect.top() + 1.0));

	// Center indicator line
	p.setPen(Qt::NoPen);
	p.setBrush(QColor("#f1f5f9"));
	p.drawRect(QRectF(capRect.left() + 2.5, capY - 1.0, capRect.width() - 5.0, 2.0));

	if (m_midiLearning) {
		p.setPen(QPen(QColor("#facc15"), 1.6));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0), 4.0, 4.0);
	}
}

void ConsoleFader::mousePressEvent(QMouseEvent *event)
{
	if (!m_interactive || m_locked || event->button() != Qt::LeftButton) {
		QWidget::mousePressEvent(event);
		return;
	}
	m_dragging = true;
	m_lastDragY = event->position().y();
	if (!(event->modifiers() & Qt::ShiftModifier)) {
		float def = yToDeflection(m_lastDragY);
		m_deflection = def;
		if (m_fader)
			obs_fader_set_deflection(m_fader, def);
		emit deflectionChanged(def);
		update();
	}
	event->accept();
}

void ConsoleFader::mouseMoveEvent(QMouseEvent *event)
{
	if (!m_dragging || !m_interactive || m_locked) {
		QWidget::mouseMoveEvent(event);
		return;
	}
	const qreal curY = event->position().y();
	float def;
	if (event->modifiers() & Qt::ShiftModifier) {
		const qreal dy = m_lastDragY - curY;
		def = std::clamp(m_deflection + static_cast<float>(dy) * 0.0015f, 0.0f, 1.0f);
	} else {
		def = yToDeflection(curY);
	}
	m_lastDragY = curY;
	m_deflection = def;
	if (m_fader)
		obs_fader_set_deflection(m_fader, def);
	emit deflectionChanged(def);
	update();
	event->accept();
}

void ConsoleFader::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_dragging && event->button() == Qt::LeftButton) {
		m_dragging = false;
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void ConsoleFader::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (!m_interactive || m_locked || event->button() != Qt::LeftButton) {
		QWidget::mouseDoubleClickEvent(event);
		return;
	}
	m_deflection = 1.0f;
	if (m_fader)
		obs_fader_set_deflection(m_fader, 1.0f);
	emit deflectionChanged(1.0f);
	update();
	event->accept();
}

void ConsoleFader::wheelEvent(QWheelEvent *event)
{
	if (!m_interactive || m_locked) {
		QWidget::wheelEvent(event);
		return;
	}
	const qreal delta = event->angleDelta().y() / 120.0;
	if (std::abs(delta) > 0.0) {
		const float step = (event->modifiers() & Qt::ShiftModifier) ? 0.005f : 0.02f;
		float def = std::clamp(m_deflection + static_cast<float>(delta) * step, 0.0f, 1.0f);
		m_deflection = def;
		if (m_fader)
			obs_fader_set_deflection(m_fader, def);
		emit deflectionChanged(def);
		update();
	}
	event->accept();
}

/* ============================================================================
 * ConsoleMeter
 * ========================================================================== */

QPointer<QTimer> ConsoleMeter::sharedTimer()
{
	static QPointer<QTimer> timer;
	if (!timer) {
		timer = new QTimer();
		timer->setTimerType(Qt::PreciseTimer);
		timer->start(33); // ~30 fps smooth metering
	}
	return timer;
}

ConsoleMeter::ConsoleMeter(obs_source_t *source, QWidget *parent)
	: QWidget(parent),
	  m_obsVolMeter(source ? obs_volmeter_create(OBS_FADER_LOG) : nullptr)
{
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	setToolTip(tr("Click top peak indicator to reset clip"));

	if (m_obsVolMeter && source) {
		obs_volmeter_add_callback(m_obsVolMeter, obsVolMeterChanged, this);
		obs_volmeter_attach_source(m_obsVolMeter, source);
	}

	connect(sharedTimer(), &QTimer::timeout, this, &ConsoleMeter::onTick);
}

ConsoleMeter::~ConsoleMeter()
{
	if (m_obsVolMeter) {
		obs_volmeter_remove_callback(m_obsVolMeter, obsVolMeterChanged, this);
	}
}

void ConsoleMeter::obsVolMeterChanged(void *data, const float[MAX_AUDIO_CHANNELS],
				      const float peak[MAX_AUDIO_CHANNELS], const float inputPeak[MAX_AUDIO_CHANNELS])
{
	auto *meter = static_cast<ConsoleMeter *>(data);
	QMutexLocker lock(&meter->m_mutex);
	float l = peak[0];
	float r = peak[1];
	// peak includes Main, so work from the level before the fader. A silent peak with Main up means
	// push-to-talk or push-to-mute is holding the source closed.
	if (meter->m_mainSilent || std::isfinite(l))
		l = inputPeak[0] + meter->m_nextGainDb[0];
	if (meter->m_mainSilent || std::isfinite(r))
		r = inputPeak[1] + meter->m_nextGainDb[1];
	if (meter->m_sideLost[0])
		l = r;
	else if (meter->m_sideLost[1])
		r = l;
	meter->m_nextGainDb = meter->m_trackGainDb;
	// Mono sources put audio only in channel 0; mirror to right bar if ch1 is silent -inf
	if (!std::isfinite(r) || r <= -192.0f)
		r = l;
	meter->m_currentPeakL = l;
	meter->m_currentPeakR = r;
	meter->m_lastUpdateNs = os_gettime_ns();
}

void ConsoleMeter::setTrackLevel(const ConsoleLevel &own, const ConsoleLevel &applied)
{
	const auto ownGain = consoleBalanceGains(own.balance);
	const auto appliedGain = consoleBalanceGains(applied.balance);

	QMutexLocker lock(&m_mutex);
	m_mainSilent = applied.volume <= 0.0f && own.volume > 0.0f;
	for (int i = 0; i < 2; ++i) {
		// Main panned hard over leaves nothing to measure on the far side; mirror the near side.
		m_sideLost[i] = appliedGain[i] < 0.01f && ownGain[i] >= 0.01f;
		const float panGain = appliedGain[i] < 0.01f ? 1.0f : ownGain[i] / appliedGain[i];
		const float gainDb = obs_mul_to_db(own.volume * panGain);
		// OBS's peak meter still holds a few samples from before a pan change. Use the lower gain
		// for them, or a pan jump reads too high and lights CLIP.
		m_nextGainDb[i] = std::min(m_nextGainDb[i], gainDb);
		m_trackGainDb[i] = gainDb;
	}
}

void ConsoleMeter::setManualPeakDb(float leftDb, float rightDb)
{
	QMutexLocker lock(&m_mutex);
	m_currentPeakL = leftDb;
	m_currentPeakR = rightDb;
	m_lastUpdateNs = os_gettime_ns();
}

void ConsoleMeter::setMeterStyle(ConsoleMeterStyle style)
{
	m_style = style;
	update();
}

void ConsoleMeter::setMuted(bool muted)
{
	m_muted = muted;
	update();
}

void ConsoleMeter::setDecayRate(qreal rate)
{
	if (rate > 0.0)
		m_decayRate = rate;
}

void ConsoleMeter::setPeakMeterType(enum obs_peak_meter_type type)
{
	if (m_obsVolMeter)
		obs_volmeter_set_peak_meter_type(m_obsVolMeter, type);
}

void ConsoleMeter::resetClip()
{
	m_clipped = false;
	m_maxDb = kMinDb;
	update();
}

float ConsoleMeter::dbToNorm(float db) const
{
	if (!std::isfinite(db) || db <= kMinDb)
		return 0.0f;
	if (db >= 0.0f)
		return 1.0f;
	return (db - kMinDb) / (0.0f - kMinDb);
}

void ConsoleMeter::onTick()
{
	if (!isVisible())
		return;

	const uint64_t now = os_gettime_ns();
	const qreal dt = m_lastTickNs ? std::min<qreal>(0.1, (now - m_lastTickNs) * 1e-9) : 0.033;
	m_lastTickNs = now;

	float peakL = kMinDb;
	float peakR = kMinDb;
	uint64_t lastUp = 0;
	{
		QMutexLocker lock(&m_mutex);
		peakL = m_currentPeakL;
		peakR = m_currentPeakR;
		lastUp = m_lastUpdateNs;
	}

	// Idle decay if no callback for > 250ms
	if (lastUp == 0 || (now - lastUp) > 250000000ULL) {
		peakL = kMinDb;
		peakR = kMinDb;
	}

	const float targetL = dbToNorm(peakL);
	const float targetR = dbToNorm(peakR);
	const float decayStep = static_cast<float>((m_decayRate / 60.0) * dt);

	auto stepLevel = [&](float &cur, float target) {
		if (target >= cur)
			cur = target;
		else
			cur = std::max(target, cur - decayStep);
	};

	const float prevL = m_displayL;
	const float prevR = m_displayR;
	const float prevHoldL = m_peakHoldL;
	const float prevHoldR = m_peakHoldR;

	stepLevel(m_displayL, targetL);
	stepLevel(m_displayR, targetR);

	constexpr uint64_t kHoldNs = 1500000000ULL; // 1.5s peak hold
	auto stepHold = [&](float &hold, uint64_t &holdTime, float cur) {
		if (cur >= hold) {
			hold = cur;
			holdTime = now;
		} else if (now - holdTime > kHoldNs) {
			hold = std::max(cur, hold - decayStep * 0.65f);
		}
	};
	stepHold(m_peakHoldL, m_peakHoldTimeL, m_displayL);
	stepHold(m_peakHoldR, m_peakHoldTimeR, m_displayR);

	const float topDb = std::max(peakL, peakR);
	if (topDb > m_maxDb)
		m_maxDb = std::min(topDb, 0.0f);
	if (topDb >= -0.5f)
		m_clipped = true;

	if (std::abs(m_displayL - prevL) > 0.001f || std::abs(m_displayR - prevR) > 0.001f ||
	    std::abs(m_peakHoldL - prevHoldL) > 0.001f || std::abs(m_peakHoldR - prevHoldR) > 0.001f) {
		update();
	}
}

void ConsoleMeter::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const int ledH = 13;
	const int gap = 3;
	const int wellW = 20;
	const int x = (width() - wellW) / 2;

	// 1. Top peak / clip indicator LED
	QRectF clipRect(x, 0, wellW, ledH);
	p.setPen(QPen(m_clipped ? QColor("#ef4444") : QColor("#262b34"), 1.0));
	p.setBrush(m_clipped ? QColor("#dc2626") : QColor("#101216"));
	p.drawRoundedRect(clipRect.adjusted(0.5, 0.5, -0.5, -0.5), 2.0, 2.0);

	QString clipText;
	if (m_clipped) {
		clipText = QStringLiteral("CLIP");
	} else if (m_maxDb > kMinDb + 0.5f) {
		clipText = (m_maxDb > -0.5f) ? QStringLiteral("0") : QString::number(static_cast<int>(std::round(m_maxDb)));
	} else {
		clipText = QStringLiteral("—");
	}

	p.setFont(monoFont(m_clipped ? 6.2 : 7.0, m_clipped ? QFont::Bold : QFont::Normal));
	p.setPen(m_clipped ? QColor("#ffffff") : QColor("#7c8594"));
	p.drawText(clipRect, Qt::AlignCenter, clipText);

	// 2. Recessed stereo meter well
	QRectF wellRect(x, ledH + gap, wellW, std::max(20, height() - ledH - gap));
	p.setPen(QPen(QColor("#252a33"), 1.0));
	p.setBrush(QColor("#0a0c10"));
	p.drawRoundedRect(wellRect.adjusted(0.5, 0.5, -0.5, -0.5), 2.0, 2.0);

	const QRectF inner = wellRect.adjusted(2.5, 2.5, -2.5, -2.5);
	const qreal barGap = 2.0;
	const qreal barW = (inner.width() - barGap) / 2.0;
	QRectF barL(inner.left(), inner.top(), barW, inner.height());
	QRectF barR(inner.left() + barW + barGap, inner.top(), barW, inner.height());

	auto drawBar = [&](const QRectF &bar, float level, float peakHold) {
		// Unlit meter background
		p.setPen(Qt::NoPen);
		p.setBrush(QColor("#141820"));
		p.drawRect(bar);

		// Lit gradient fill
		if (level > 0.002f) {
			const qreal fillH = bar.height() * std::clamp(level, 0.0f, 1.0f);
			QRectF fillRect(bar.left(), bar.bottom() - fillH, bar.width(), fillH);

			QLinearGradient grad(bar.bottomLeft(), bar.topLeft());
			if (m_muted) {
				grad.setColorAt(0.0, QColor("#363d48"));
				grad.setColorAt(1.0, QColor("#5c6472"));
			} else {
				grad.setColorAt(0.00, QColor("#16a34a"));
				grad.setColorAt(0.58, QColor("#22c55e"));
				grad.setColorAt(0.78, QColor("#eab308"));
				grad.setColorAt(0.90, QColor("#f97316"));
				grad.setColorAt(1.00, QColor("#ef4444"));
			}
			p.setBrush(grad);
			p.drawRect(fillRect);
		}

		// Segmented LED mask
		if (m_style == ConsoleMeterStyle::SegmentedLED) {
			p.setBrush(QColor(10, 12, 16, 225));
			for (qreal y = bar.bottom(); y > bar.top(); y -= 5.0) {
				p.drawRect(QRectF(bar.left(), y - 2.0, bar.width(), 2.0));
			}
		}

		// Peak-hold tick
		if (peakHold > 0.01f) {
			const qreal py = bar.bottom() - bar.height() * std::clamp(peakHold, 0.0f, 1.0f);
			p.setBrush(m_muted ? QColor("#7c8594") : QColor("#e2e8f0"));
			p.drawRect(QRectF(bar.left(), std::max(bar.top(), py - 1.5), bar.width(), 2.0));
		}
	};

	drawBar(barL, m_displayL, m_peakHoldL);
	drawBar(barR, m_displayR, m_peakHoldR);
}

void ConsoleMeter::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && event->position().y() <= 18.0) {
		resetClip();
		event->accept();
		return;
	}
	QWidget::mousePressEvent(event);
}

/* ============================================================================
 * ConsoleButton
 * ========================================================================== */

ConsoleButton::ConsoleButton(const QString &label, Role role, QWidget *parent)
	: QAbstractButton(parent),
	  m_role(role)
{
	setText(label);
	setCheckable(true);
	setCursor(Qt::PointingHandCursor);
	setAttribute(Qt::WA_Hover);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ConsoleButton::setAccentColor(const QColor &color)
{
	m_accent = color;
	update();
}

void ConsoleButton::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	QLinearGradient grad(r.topLeft(), r.bottomLeft());
	QColor borderColor("#2d333f");
	QColor textColor("#8c95a6");

	if (isChecked()) {
		switch (m_role) {
		case Role::Mute:
			grad.setColorAt(0.0, QColor("#dc2626"));
			grad.setColorAt(1.0, QColor("#991b1b"));
			borderColor = QColor("#ef4444");
			textColor = QColor("#ffffff");
			break;
		case Role::Solo:
			grad.setColorAt(0.0, QColor("#eab308"));
			grad.setColorAt(1.0, QColor("#a16207"));
			borderColor = QColor("#facc15");
			textColor = QColor("#111317");
			break;
		case Role::Monitor:
			grad.setColorAt(0.0, m_accent);
			grad.setColorAt(1.0, m_accent.darker(140));
			borderColor = m_accent;
			textColor = QColor("#0b111a");
			break;
		}
	} else {
		grad.setColorAt(0.0, underMouse() ? QColor("#2f3542") : QColor("#272c36"));
		grad.setColorAt(1.0, underMouse() ? QColor("#222731") : QColor("#1d2129"));
		if (underMouse()) {
			borderColor = QColor("#3f4756");
			textColor = QColor("#e4e7ec");
		}
	}

	p.setPen(QPen(borderColor, 1.0));
	p.setBrush(grad);
	p.drawRoundedRect(r, 3.0, 3.0);

	// Subtle top inner bevel
	p.setPen(QPen(QColor(255, 255, 255, isChecked() ? 65 : 18), 1.0));
	p.drawLine(QPointF(r.left() + 2.0, r.top() + 1.0), QPointF(r.right() - 2.0, r.top() + 1.0));

	p.setFont(uiFont(8.5, QFont::Bold));
	p.setPen(textColor);
	p.drawText(rect(), Qt::AlignCenter, text());

	if (m_midiLearning) {
		p.setPen(QPen(QColor("#facc15"), 1.6));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(r, 3.0, 3.0);
	}
}

/* ============================================================================
 * ConsoleScribbleStrip
 * ========================================================================== */

ConsoleScribbleStrip::ConsoleScribbleStrip(QWidget *parent) : QWidget(parent)
{
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	setToolTip(tr("Click to choose track color · Drag left/right to reorder · Right-click for menu"));
}

void ConsoleScribbleStrip::setTitle(const QString &title)
{
	m_title = title;
	update();
}

void ConsoleScribbleStrip::setSubtitle(const QString &subtitle)
{
	m_subtitle = subtitle.toUpper();
	update();
}

void ConsoleScribbleStrip::setColor(const QColor &color)
{
	if (!color.isValid())
		return;
	m_color = color;
	update();
}

void ConsoleScribbleStrip::setColorIndex(int index)
{
	m_color = consoleScribbleColor(index);
	update();
}

void ConsoleScribbleStrip::setUltraShort(bool ultraShort)
{
	if (m_ultraShort == ultraShort)
		return;
	m_ultraShort = ultraShort;
	updateGeometry();
	update();
}

void ConsoleScribbleStrip::showColorPicker()
{
	class ColorSwatchButton : public QAbstractButton {
	public:
		ColorSwatchButton(const QColor &c, bool selected, QWidget *parent)
			: QAbstractButton(parent),
			  m_swatch(c),
			  m_selected(selected)
		{
			setCursor(Qt::PointingHandCursor);
			setAttribute(Qt::WA_Hover);
			setFixedSize(22, 22);
		}

	protected:
		void paintEvent(QPaintEvent *) override
		{
			QPainter p(this);
			p.setRenderHint(QPainter::Antialiasing, true);
			QRectF r = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);
			p.setPen(m_selected ? QPen(QColor("#ffffff"), 2.0)
					    : QPen(underMouse() ? QColor("#cbd5e1") : QColor(0, 0, 0, 120), 1.0));
			p.setBrush(m_swatch);
			p.drawRoundedRect(r, 4.0, 4.0);
		}

	private:
		QColor m_swatch;
		bool m_selected;
	};

	class ColorPickerPopup : public QFrame {
	public:
		explicit ColorPickerPopup(QWidget *parent)
			: QFrame(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
		{
			setAttribute(Qt::WA_TranslucentBackground);
			setAttribute(Qt::WA_DeleteOnClose);
		}

	protected:
		void paintEvent(QPaintEvent *) override
		{
			QPainter p(this);
			p.setRenderHint(QPainter::Antialiasing, true);
			QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
			p.setPen(QPen(QColor("#3b4454"), 1.0));
			p.setBrush(QColor("#1b1f27"));
			p.drawRoundedRect(r, 7.0, 7.0);
		}
	};

	auto *popup = new ColorPickerPopup(this);
	auto *root = new QVBoxLayout(popup);
	root->setContentsMargins(10, 9, 10, 10);
	root->setSpacing(7);

	auto *hdr = new QLabel(tr("TRACK COLOR"), popup);
	consoleStyleLabel(hdr, uiFont(7.8, QFont::Bold),
			  "color: #7c8594; background: transparent;");
	root->addWidget(hdr);

	auto *grid = new QGridLayout();
	grid->setContentsMargins(0, 0, 0, 0);
	grid->setSpacing(5);

	const auto &palette = consoleScribblePalette();
	for (int i = 0; i < static_cast<int>(palette.size()); ++i) {
		const QColor &c = palette[i];
		const bool selected = (c.name().compare(m_color.name(), Qt::CaseInsensitive) == 0);
		auto *sw = new ColorSwatchButton(c, selected, popup);
		connect(sw, &QAbstractButton::clicked, popup, [this, popup, c]() {
			setColor(c);
			emit colorChanged(c);
			popup->close();
		});
		grid->addWidget(sw, i / 6, i % 6);
	}
	root->addLayout(grid);

	auto *customBtn = new ConsolePopupOptionButton(tr("Custom Color…"), popup);
	customBtn->setCheckable(false);
	connect(customBtn, &QAbstractButton::clicked, popup, [this, popup]() {
		popup->close();
		QColor chosen = QColorDialog::getColor(m_color, window(), tr("Select Track Color"));
		if (chosen.isValid()) {
			setColor(chosen);
			emit colorChanged(chosen);
		}
	});
	root->addWidget(customBtn);

	popup->adjustSize();
	QPoint pos = mapToGlobal(QPoint(0, -popup->height() - 4));
	if (QScreen *screen = QGuiApplication::screenAt(mapToGlobal(rect().center()))) {
		QRect avail = screen->availableGeometry();
		if (pos.y() < avail.top()) {
			pos.setY(mapToGlobal(QPoint(0, height() + 4)).y());
		}
		if (pos.x() + popup->width() > avail.right()) {
			pos.setX(avail.right() - popup->width());
		}
		if (pos.x() < avail.left()) {
			pos.setX(avail.left());
		}
	}
	popup->move(pos);
	popup->show();
}

void ConsoleScribbleStrip::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	// Background plate
	p.fillRect(rect(), QColor("#14171c"));

	// Top hairline
	p.setPen(QPen(QColor("#262b35"), 1.0));
	p.drawLine(0, 0, width(), 0);

	// Title
	p.setFont(uiFont(9.5, QFont::DemiBold));
	p.setPen(QColor("#edf0f5"));
	QRect titleRect = m_ultraShort ? QRect(4, 3, width() - 8, height() - 9) : QRect(4, 4, width() - 8, 14);
	QString elided = p.fontMetrics().elidedText(m_title, Qt::ElideRight, titleRect.width());
	p.drawText(titleRect, Qt::AlignCenter, elided);

	// Subtitle (GLOBAL / ACTIVE / INACTIVE / MASTER BUS)
	if (!m_ultraShort) {
		p.setFont(uiFont(7.2, QFont::Medium));
		p.setPen(QColor("#7c8594"));
		QRect subRect(4, 18, width() - 8, 11);
		p.drawText(subRect, Qt::AlignCenter, m_subtitle);
	}

	// Bottom track color bar
	p.fillRect(QRect(0, height() - 4, width(), 4), m_color);
}

void ConsoleScribbleStrip::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && m_colorClickable) {
		m_pressActive = true;
		m_draggingOrder = false;
		m_pressGlobalPos = event->globalPosition().toPoint();
		event->accept();
		return;
	}
	if (event->button() == Qt::RightButton) {
		emit contextMenuRequested(event->globalPosition().toPoint());
		event->accept();
		return;
	}
	QWidget::mousePressEvent(event);
}

void ConsoleScribbleStrip::mouseMoveEvent(QMouseEvent *event)
{
	if (m_pressActive && (event->buttons() & Qt::LeftButton)) {
		QPoint gp = event->globalPosition().toPoint();
		if (!m_draggingOrder && (gp - m_pressGlobalPos).manhattanLength() >= QApplication::startDragDistance()) {
			m_draggingOrder = true;
			setCursor(Qt::ClosedHandCursor);
		}
		if (m_draggingOrder) {
			emit dragOrderMoved(gp);
			event->accept();
			return;
		}
	}
	QWidget::mouseMoveEvent(event);
}

void ConsoleScribbleStrip::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_pressActive && event->button() == Qt::LeftButton) {
		m_pressActive = false;
		if (m_draggingOrder) {
			m_draggingOrder = false;
			setCursor(Qt::PointingHandCursor);
			emit dragOrderFinished();
		} else {
			showColorPicker();
		}
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

/* ============================================================================
 * ConsoleMainStrip
 * ========================================================================== */

ConsoleMainStrip::ConsoleMainStrip(QWidget *parent) : QFrame(parent)
{
	setFrameShape(QFrame::NoFrame);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	setFixedWidth(static_cast<int>(ConsoleDensity::Standard));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(1, 1, 1, 1);
	root->setSpacing(0);

	// Top header matching the inserts section
	auto *insHeader = new QWidget(this);
	auto *insLay = new QVBoxLayout(insHeader);
	insLay->setContentsMargins(5, 5, 5, 5);
	insLay->setSpacing(3);
	m_busHeaderLabel = new QLabel(QStringLiteral("MAIN BUS"), insHeader);
	m_busHeaderLabel->setAlignment(Qt::AlignCenter);
	consoleStyleLabel(m_busHeaderLabel, uiFont(7.5, QFont::Bold),
			  "color: #5e6675; background: transparent; border: none;");
	insLay->addWidget(m_busHeaderLabel);

	m_trackBadgeLabel = new QLabel(QStringLiteral("Track 1"), insHeader);
	m_trackBadgeLabel->setAlignment(Qt::AlignCenter);
	consoleStyleLabel(m_trackBadgeLabel, monoFont(8.5, QFont::Medium),
			  "color: #9aa3b2; background: #12151a; border: 1px solid #2a303b; border-radius: 3px; padding: 2px 4px;");
	insLay->addWidget(m_trackBadgeLabel);
	m_insertsSpacer = insHeader;
	root->addWidget(insHeader);

	// Interactive Main Out stereo pan knob
	m_panKnob = new ConsolePanKnob(this);
	m_panKnob->setReadOnly(false);
	m_panKnob->setToolTip(tr("Main Out stereo balance · Drag vertically (Shift = fine) · Double-click = Center · Right-click for MIDI Learn"));
	connect(m_panKnob, &ConsolePanKnob::balanceChanged, this, [this](float bal) { setMasterBalance(bal, true); });
	root->addWidget(m_panKnob);

	// Fader + Meter bay
	auto *bay = new QWidget(this);
	bay->setStyleSheet("background: #13151a; border-top: 1px solid #121418; border-bottom: 1px solid #121418;");
	auto *bayLay = new QHBoxLayout(bay);
	bayLay->setContentsMargins(4, 8, 4, 6);
	bayLay->setSpacing(3);

	m_fader = new ConsoleFader(nullptr, bay);
	m_fader->setMasterStyle(true);
	m_fader->setInteractive(true);
	connect(m_fader, &ConsoleFader::deflectionChanged, this,
		[this](float def) { setMasterDeflection(def, true); });

	m_meter = new ConsoleMeter(nullptr, bay);

	bayLay->addWidget(m_fader);
	bayLay->addWidget(m_meter);
	root->addWidget(bay, 1);

	// Master Mute button
	auto *btnWrap = new QWidget(this);
	auto *btnLay = new QHBoxLayout(btnWrap);
	btnLay->setContentsMargins(5, 6, 5, 4);
	btnLay->setSpacing(3);

	m_muteBtn = new ConsoleButton(QStringLiteral("MUTE ALL"), ConsoleButton::Role::Mute, btnWrap);
	m_muteBtn->setToolTip(tr("Mute / unmute all active audio sources · Right-click for MIDI Learn"));
	connect(m_muteBtn, &QAbstractButton::clicked, this, &ConsoleMainStrip::masterMuteToggled);

	static const QString kMainBusUuid = QStringLiteral("__console_main_out__");
	auto attachMainMidiMenu = [this](QWidget *w, ConsoleMidiTarget target, const QString &label) {
		w->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(w, &QWidget::customContextMenuRequested, this, [w, target, label](const QPoint &pos) {
			auto *midi = ConsoleMidiManager::instance();
			QMenu menu(w);
			if (midi->isLearningTarget(kMainBusUuid, target)) {
				QAction *cancelAct = menu.addAction(tr("Cancel MIDI Learn"));
				connect(cancelAct, &QAction::triggered, midi, &ConsoleMidiManager::cancelLearn);
			} else {
				QAction *learnAct = menu.addAction(tr("MIDI Learn %1…").arg(label));
				connect(learnAct, &QAction::triggered, w,
					[midi, target]() { midi->startLearn(kMainBusUuid, target); });
			}
			if (auto binding = midi->bindingFor(kMainBusUuid, target)) {
				QAction *clearAct = menu.addAction(tr("Clear MIDI (%1)").arg(binding->displayLabel()));
				connect(clearAct, &QAction::triggered, w,
					[midi, target]() { midi->clearBinding(kMainBusUuid, target); });
			}
			menu.exec(w->mapToGlobal(pos));
		});
	};

	attachMainMidiMenu(m_fader, ConsoleMidiTarget::Fader, tr("Main Fader"));
	attachMainMidiMenu(m_panKnob, ConsoleMidiTarget::Pan, tr("Main Pan"));
	attachMainMidiMenu(m_muteBtn, ConsoleMidiTarget::Mute, tr("Mute All"));

	auto *midi = ConsoleMidiManager::instance();
	connect(midi, &ConsoleMidiManager::learnStateChanged, this, [this, midi](bool, QString, ConsoleMidiTarget) {
		if (m_fader)
			m_fader->setMidiLearning(midi->isLearningTarget(kMainBusUuid, ConsoleMidiTarget::Fader));
		if (m_panKnob)
			m_panKnob->setMidiLearning(midi->isLearningTarget(kMainBusUuid, ConsoleMidiTarget::Pan));
		if (m_muteBtn)
			m_muteBtn->setMidiLearning(midi->isLearningTarget(kMainBusUuid, ConsoleMidiTarget::Mute));
	});
	connect(midi, &ConsoleMidiManager::controlMappedValue, this,
		[this](QString srcId, ConsoleMidiTarget target, float norm, bool) {
			if (srcId != kMainBusUuid)
				return;
			if (target == ConsoleMidiTarget::Fader) {
				setMasterDeflection(norm, true);
			} else if (target == ConsoleMidiTarget::Pan) {
				setMasterBalance(norm, true);
			} else if (target == ConsoleMidiTarget::Mute && m_muteBtn) {
				emit masterMuteToggled(!m_muteBtn->isChecked());
			}
		});

	btnLay->addWidget(m_muteBtn);
	root->addWidget(btnWrap);

	// Numeric dB readout
	auto *dbWrap = new QWidget(this);
	auto *dbLay = new QHBoxLayout(dbWrap);
	dbLay->setContentsMargins(5, 2, 5, 5);
	m_dbLabel = new QLabel(QStringLiteral("0.0 dB"), dbWrap);
	m_dbLabel->setAlignment(Qt::AlignCenter);
	consoleStyleLabel(m_dbLabel, monoFont(8.5),
			  "color: #c8d0dc; background: #101216; border: 1px solid #232831; border-radius: 3px; padding: 2px 3px;");
	dbLay->addWidget(m_dbLabel);
	root->addWidget(dbWrap);

	// Start Main Out VCA at unity (0.0 dB, Center)
	setMasterDeflection(1.0f, false);
	setMasterBalance(0.5f, false);

	// Scribble strip
	m_scribble = new ConsoleScribbleStrip(this);
	m_scribble->setTitle(ConsoleConfig::instance().busTrackName(0));
	m_scribble->setSubtitle(QStringLiteral("Master Bus"));
	m_scribble->setColorIndex(5); // Gold
	m_scribble->setColorClickable(false);
	m_scribble->installEventFilter(this);
	if (m_trackBadgeLabel)
		m_trackBadgeLabel->installEventFilter(this);
	root->addWidget(m_scribble);

	// Tap OBS Track 1 audio output for live master metering
	audio_t *audio = obs_get_audio();
	if (audio) {
		m_connected = audio_output_connect(audio, 0, nullptr, &ConsoleMainStrip::audioTapCallback, this);
	}

	connect(&m_pollTimer, &QTimer::timeout, this, [this]() {
		float l = m_tapPeakL.exchange(kMinDb, std::memory_order_relaxed);
		float r = m_tapPeakR.exchange(kMinDb, std::memory_order_relaxed);
		if (l > kMinDb || r > kMinDb)
			m_meter->setManualPeakDb(l, r);
	});
	m_pollTimer.start(33);
}

ConsoleMainStrip::~ConsoleMainStrip()
{
	m_pollTimer.stop();
	if (m_connected) {
		audio_t *audio = obs_get_audio();
		if (audio)
			audio_output_disconnect(audio, 0, &ConsoleMainStrip::audioTapCallback, this);
		m_connected = false;
	}
}

void ConsoleMainStrip::audioTapCallback(void *param, size_t, struct audio_data *data)
{
	auto *self = static_cast<ConsoleMainStrip *>(param);
	if (!data || data->frames == 0)
		return;

	auto channelPeakDb = [&](const uint8_t *plane) -> float {
		if (!plane)
			return kMinDb;
		const auto *samples = reinterpret_cast<const float *>(plane);
		float peak = 0.0f;
		for (uint32_t i = 0; i < data->frames; ++i) {
			float v = std::abs(samples[i]);
			if (v > peak)
				peak = v;
		}
		if (peak <= 1e-6f)
			return kMinDb;
		return std::max(kMinDb, 20.0f * std::log10(peak));
	};

	float dbL = channelPeakDb(data->data[0]);
	float dbR = data->data[1] ? channelPeakDb(data->data[1]) : dbL;

	// Atomically keep the max peak since the last UI poll
	float prevL = self->m_tapPeakL.load(std::memory_order_relaxed);
	while (dbL > prevL && !self->m_tapPeakL.compare_exchange_weak(prevL, dbL, std::memory_order_relaxed)) {}

	float prevR = self->m_tapPeakR.load(std::memory_order_relaxed);
	while (dbR > prevR && !self->m_tapPeakR.compare_exchange_weak(prevR, dbR, std::memory_order_relaxed)) {}
}

void ConsoleMainStrip::applyOptions(const ConsoleOptions &opts)
{
	const bool compact = (opts.density == ConsoleDensity::Compact);
	setFixedWidth(static_cast<int>(opts.density));
	m_fader->setCompact(compact);
	m_meter->setMeterStyle(opts.meterStyle);
	m_panKnob->setAccentColor(consoleAccentColor(opts.accent));
	m_muteBtn->setText(compact ? QStringLiteral("MUTE") : QStringLiteral("MUTE ALL"));
	update();
}

void ConsoleMainStrip::setMasterMuted(bool muted)
{
	m_muteBtn->setChecked(muted);
	m_meter->setMuted(muted);
	ConsoleMidiManager::instance()->setControlState(QStringLiteral("__console_main_out__"), ConsoleMidiTarget::Mute, muted);
}

void ConsoleMainStrip::setHeightMode(bool collapsedInserts, bool ultraShort)
{
	if (m_busHeaderLabel) {
		m_busHeaderLabel->setVisible(!collapsedInserts);
	}
	if (m_trackBadgeLabel) {
		m_trackBadgeLabel->setFixedHeight(collapsedInserts ? 22 : 20);
	}
	if (m_scribble) {
		m_scribble->setUltraShort(ultraShort);
	}
}

void ConsoleMainStrip::setMasterDeflection(float def, bool applyAudio)
{
	def = std::clamp(def, 0.0f, 1.0f);
	if (m_fader) {
		m_fader->setDeflection(def);
	}

	// Match OBS_FADER_LOG curve (LOG_RANGE_DB = 96.0, LOG_OFFSET_DB = 6.0)
	float db = -96.0f;
	float mul = 0.0f;
	if (def >= 0.9999f) {
		db = 0.0f;
		mul = 1.0f;
	} else if (def > 0.0005f) {
		constexpr double kLogRangeDb = 96.0;
		constexpr double kLogOffsetDb = 6.0;
		const double logVal =
			(1.0 - static_cast<double>(def)) * (std::log10(kLogRangeDb + kLogOffsetDb) - std::log10(kLogOffsetDb)) +
			std::log10(kLogOffsetDb);
		db = static_cast<float>(-(std::pow(10.0, logVal) - kLogOffsetDb));
		mul = std::pow(10.0f, db / 20.0f);
	}

	if (m_dbLabel) {
		m_dbLabel->setText(def <= 0.0005f ? QStringLiteral("-∞ dB")
						  : QString::number(db, 'f', 1).append(" dB"));
	}

	if (applyAudio) {
		emit vcaGainChanged(mul);
	}
}

void ConsoleMainStrip::setMasterBalance(float bal, bool applyAudio)
{
	bal = std::clamp(bal, 0.0f, 1.0f);
	if (m_panKnob) {
		m_panKnob->setBalance(bal, false);
	}
	if (applyAudio) {
		emit vcaBalanceChanged(bal);
	}
}

void ConsoleMainStrip::refreshTrackInfo()
{
	if (m_scribble)
		m_scribble->setTitle(ConsoleConfig::instance().busTrackName(0));
}

bool ConsoleMainStrip::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::ToolTip && (watched == m_scribble || watched == m_trackBadgeLabel)) {
		auto *he = static_cast<QHelpEvent *>(event);
		QToolTip::showText(he->globalPos(),
				   ConsoleConfig::instance().obsTrackTooltipHtml(0, m_muteBtn && m_muteBtn->isChecked()),
				   qobject_cast<QWidget *>(watched));
		return true;
	}
	return QFrame::eventFilter(watched, event);
}

void ConsoleMainStrip::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	QLinearGradient bg(r.topLeft(), r.bottomLeft());
	bg.setColorAt(0.0, QColor("#252932"));
	bg.setColorAt(0.45, QColor("#1d2028"));
	bg.setColorAt(1.0, QColor("#181b21"));

	p.setPen(QPen(QColor("#3a4252"), 1.0));
	p.setBrush(bg);
	p.drawRoundedRect(r, 5.0, 5.0);
}

/* ============================================================================
 * ConsoleBusAssignBar (SEND button + color-mapped 6-track popup)
 * ========================================================================== */

namespace {

QColor busTrackDisplayColor(int trackIdx)
{
	if (trackIdx == 0)
		return consoleScribbleColor(5); // Gold for Track 1 (Main Out)
	return ConsoleConfig::instance().busTrackColor(trackIdx);
}

QString busTrackDisplayName(int trackIdx)
{
	return ConsoleConfig::instance().busTrackName(trackIdx);
}

class ConsoleSendTrackRow : public QAbstractButton {
public:
	ConsoleSendTrackRow(int trackIdx, bool on, QWidget *parent = nullptr)
		: QAbstractButton(parent),
		  m_trackIdx(trackIdx),
		  m_color(busTrackDisplayColor(trackIdx)),
		  m_name(busTrackDisplayName(trackIdx))
	{
		setCheckable(true);
		setChecked(on);
		setCursor(Qt::PointingHandCursor);
		setAttribute(Qt::WA_Hover);
		setFixedHeight(32);
		setToolTip(ConsoleConfig::instance().obsTrackTooltipHtml(trackIdx));
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);

		const bool on = isChecked();
		const bool hov = underMouse();
		const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

		if (on) {
			QColor fill = m_color;
			fill.setAlpha(hov ? 44 : 28);
			QColor border = m_color;
			border.setAlpha(hov ? 190 : 140);
			p.setBrush(fill);
			p.setPen(QPen(border, 1.0));
		} else {
			p.setBrush(hov ? QColor("#1a1f28") : QColor("#12151a"));
			p.setPen(QPen(hov ? QColor("#363e4e") : QColor("#262c36"), 1.0));
		}
		p.drawRoundedRect(r, 5.0, 5.0);

		// Left colored swatch bar
		QColor swatch = m_color;
		if (!on)
			swatch.setAlpha(130);
		p.setPen(Qt::NoPen);
		p.setBrush(swatch);
		p.drawRoundedRect(QRectF(r.left() + 7.0, r.top() + 7.0, 4.0, r.height() - 14.0), 2.0, 2.0);

		// Track number badge (1-6)
		const QRectF numR(r.left() + 18.0, r.center().y() - 9.0, 18.0, 18.0);
		if (on) {
			QColor nb = m_color;
			nb.setAlpha(55);
			p.setBrush(nb);
			p.setPen(QPen(m_color, 1.0));
		} else {
			p.setBrush(QColor("#1b2029"));
			p.setPen(QPen(QColor("#2d3442"), 1.0));
		}
		p.drawRoundedRect(numR, 4.0, 4.0);
		p.setFont(monoFont(8.5, QFont::Bold));
		p.setPen(on ? QColor("#ffffff") : QColor("#7b8494"));
		p.drawText(numR, Qt::AlignCenter, QString::number(m_trackIdx + 1));

		// Track name
		const QRectF nameR(numR.right() + 8.0, r.top(), r.width() - (numR.right() + 8.0) - 42.0, r.height());
		p.setFont(uiFont(10.0, QFont::DemiBold));
		p.setPen(on ? QColor("#edf1f7") : QColor("#8a93a3"));
		const QString elided = p.fontMetrics().elidedText(m_name, Qt::ElideRight, static_cast<int>(nameR.width()));
		p.drawText(nameR, Qt::AlignVCenter | Qt::AlignLeft, elided);

		// ON / OFF pill
		const QRectF stR(r.right() - 36.0, r.center().y() - 8.5, 29.0, 17.0);
		p.setPen(Qt::NoPen);
		if (on) {
			QColor sb = m_color;
			sb.setAlpha(52);
			p.setBrush(sb);
		} else {
			p.setBrush(QColor("#1a1e26"));
		}
		p.drawRoundedRect(stR, 3.0, 3.0);
		p.setFont(monoFont(7.5, QFont::Bold));
		p.setPen(on ? m_color.lighter(120) : QColor("#6b7385"));
		p.drawText(stR, Qt::AlignCenter, on ? QStringLiteral("ON") : QStringLiteral("OFF"));
	}

private:
	int m_trackIdx;
	QColor m_color;
	QString m_name;
};

class ConsoleSendPopup : public QFrame {
public:
	ConsoleSendPopup(const QString &sourceName, uint32_t mixers, std::function<void(int, bool)> onToggle,
			 std::function<void()> onClosed, QWidget *parent = nullptr)
		: QFrame(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
		  m_onClosed(std::move(onClosed))
	{
		setAttribute(Qt::WA_TranslucentBackground);
		setAttribute(Qt::WA_DeleteOnClose);
		setFixedWidth(216);

		auto *root = new QVBoxLayout(this);
		root->setContentsMargins(10, 10, 10, 10);
		root->setSpacing(5);

		auto *hdrRow = new QHBoxLayout();
		hdrRow->setContentsMargins(2, 0, 2, 4);
		auto *lbl = new QLabel(QStringLiteral("SENDS"), this);
		consoleStyleLabel(lbl, uiFont(8.0, QFont::Bold),
				  "color: #8c95a6; background: transparent;");
		auto *srcLbl = new QLabel(sourceName.isEmpty() ? QStringLiteral("Source") : sourceName, this);
		consoleStyleLabel(srcLbl, uiFont(9.5, QFont::DemiBold),
				  "color: #edf0f5; background: transparent;");
		srcLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		hdrRow->addWidget(lbl);
		hdrRow->addWidget(srcLbl, 1);
		root->addLayout(hdrRow);

		auto *sep = new QFrame(this);
		sep->setFixedHeight(1);
		sep->setStyleSheet("background: #2a2f3a;");
		root->addWidget(sep);

		for (int i = 0; i < MAX_AUDIO_MIXES; ++i) {
			const bool on = (mixers & (1u << i)) != 0;
			auto *row = new ConsoleSendTrackRow(i, on, this);
			connect(row, &QAbstractButton::toggled, this, [onToggle, i](bool checked) {
				if (onToggle)
					onToggle(i, checked);
			});
			root->addWidget(row);
		}
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
		p.setPen(QPen(QColor("#353c4a"), 1.0));
		p.setBrush(QColor("#1b1f26"));
		p.drawRoundedRect(r, 8.0, 8.0);
	}

	void closeEvent(QCloseEvent *event) override
	{
		if (m_onClosed)
			m_onClosed();
		QFrame::closeEvent(event);
	}

private:
	std::function<void()> m_onClosed;
};

} // namespace

ConsoleBusAssignBar::ConsoleBusAssignBar(QWidget *parent) : QWidget(parent)
{
	setFixedHeight(26);
	setCursor(Qt::PointingHandCursor);
	setToolTip(tr("Send to OBS Audio Tracks (1–6) — Click to choose bus routing"));
}

void ConsoleBusAssignBar::setMixers(uint32_t mask)
{
	const uint32_t clamped = mask & ((1u << MAX_AUDIO_MIXES) - 1u);
	if (m_mixers != clamped) {
		m_mixers = clamped;
		update();
	}
}

void ConsoleBusAssignBar::setSourceName(const QString &name)
{
	m_sourceName = name;
}

void ConsoleBusAssignBar::setAccentColor(const QColor &color)
{
	m_accent = color;
	update();
}

void ConsoleBusAssignBar::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const bool enabled = isEnabled();
	const bool active = enabled && (m_hovered || m_popupOpen);
	const QRectF r = QRectF(5.0, 1.0, width() - 10.0, height() - 2.0);

	QLinearGradient bg(r.topLeft(), r.bottomLeft());
	if (active) {
		bg.setColorAt(0.0, QColor("#2c3240"));
		bg.setColorAt(1.0, QColor("#202530"));
	} else {
		bg.setColorAt(0.0, QColor("#252a34"));
		bg.setColorAt(1.0, QColor("#1b1f27"));
	}
	p.setBrush(bg);
	p.setPen(QPen(active ? m_accent : QColor("#363e4d"), 1.0));
	p.drawRoundedRect(r, 4.0, 4.0);

	// Top label: SEND ▾
	p.setFont(uiFont(7.5, QFont::Bold));
	p.setPen(enabled ? QColor("#d6dde8") : QColor("#5d6574"));
	p.drawText(QRectF(r.left(), r.top() + 1.5, r.width(), 12.0), Qt::AlignCenter, QStringLiteral("SEND ▾"));

	// Bottom row: 6 color-mapped indicator dashes
	const qreal dotGap = 3.0;
	const qreal dotW = std::min(7.5, (r.width() - 10.0 - dotGap * (MAX_AUDIO_MIXES - 1)) / MAX_AUDIO_MIXES);
	const qreal dotH = 3.2;
	const qreal totalW = dotW * MAX_AUDIO_MIXES + dotGap * (MAX_AUDIO_MIXES - 1);
	const qreal startX = r.center().x() - totalW * 0.5;
	const qreal dotY = r.bottom() - 5.5;

	p.setPen(Qt::NoPen);
	for (int i = 0; i < MAX_AUDIO_MIXES; ++i) {
		const bool on = enabled && ((m_mixers & (1u << i)) != 0);
		p.setBrush(on ? busTrackDisplayColor(i) : QColor("#2b313e"));
		p.drawRoundedRect(QRectF(startX + i * (dotW + dotGap), dotY, dotW, dotH), 1.4, 1.4);
	}
}

void ConsoleBusAssignBar::mousePressEvent(QMouseEvent *event)
{
	if (!isEnabled() || event->button() != Qt::LeftButton) {
		QWidget::mousePressEvent(event);
		return;
	}
	openPopup();
	event->accept();
}

void ConsoleBusAssignBar::enterEvent(QEnterEvent *event)
{
	m_hovered = true;
	update();
	QWidget::enterEvent(event);
}

void ConsoleBusAssignBar::leaveEvent(QEvent *event)
{
	m_hovered = false;
	update();
	QWidget::leaveEvent(event);
}

void ConsoleBusAssignBar::openPopup()
{
	m_popupOpen = true;
	update();

	QPointer<ConsoleBusAssignBar> guard(this);
	auto *popup = new ConsoleSendPopup(
		m_sourceName, m_mixers,
		[guard](int idx, bool enabled) {
			if (!guard)
				return;
			const uint32_t bit = 1u << idx;
			guard->m_mixers = enabled ? (guard->m_mixers | bit) : (guard->m_mixers & ~bit);
			guard->update();
			emit guard->trackToggled(idx, enabled);
		},
		[guard]() {
			if (guard) {
				guard->m_popupOpen = false;
				guard->update();
			}
		},
		this);

	popup->adjustSize();
	// Prefer opening upward so the popup stays clear of the macOS Dock when the console is docked at the bottom
	QPoint pos = mapToGlobal(QPoint(0, 0));
	pos.setY(pos.y() - popup->height() - 4);
	if (QScreen *scr = QGuiApplication::screenAt(mapToGlobal(rect().center()))) {
		const QRect avail = scr->availableGeometry();
		if (pos.y() < avail.top())
			pos.setY(mapToGlobal(QPoint(0, height() + 4)).y());
		if (pos.x() + popup->width() > avail.right())
			pos.setX(avail.right() - popup->width() - 4);
		if (pos.x() < avail.left())
			pos.setX(avail.left() + 4);
	}
	popup->move(pos);
	popup->show();
}

/* ============================================================================
 * ConsoleBusStrip (Pure Bus Strip for OBS Tracks 2-6)
 * ========================================================================== */

ConsoleBusStrip::ConsoleBusStrip(int trackIdx, QWidget *parent)
	: QFrame(parent),
	  m_trackIdx(std::clamp(trackIdx, 1, MAX_AUDIO_MIXES - 1))
{
	setFrameShape(QFrame::NoFrame);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	setFixedWidth(64);
	setContextMenuPolicy(Qt::CustomContextMenu);
	connect(this, &QWidget::customContextMenuRequested, this,
		[this](const QPoint &pos) { showContextMenu(mapToGlobal(pos)); });

	m_busColor = ConsoleConfig::instance().busTrackColor(m_trackIdx);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(1, 1, 1, 1);
	root->setSpacing(0);

	// 1. Header (BUS + TRK N badge + N SRC routing button)
	auto *hdr = new QWidget(this);
	hdr->setStyleSheet("background: transparent; border-bottom: 1px solid #121418;");
	auto *hdrLay = new QVBoxLayout(hdr);
	hdrLay->setContentsMargins(4, 5, 4, 5);
	hdrLay->setSpacing(3);

	m_busHeaderLabel = new QLabel(QStringLiteral("BUS"), hdr);
	m_busHeaderLabel->setAlignment(Qt::AlignCenter);
	consoleStyleLabel(m_busHeaderLabel, uiFont(7.5, QFont::Bold),
			  "color: #6b7385; background: transparent; border: none;");
	hdrLay->addWidget(m_busHeaderLabel);

	m_trackBadgeLabel = new QLabel(QStringLiteral("TRK %1").arg(m_trackIdx + 1), hdr);
	m_trackBadgeLabel->setAlignment(Qt::AlignCenter);
	m_trackBadgeLabel->setFixedHeight(20);
	updateBadgeStyle();
	hdrLay->addWidget(m_trackBadgeLabel);

	auto *routingBtn = new QPushButton(QStringLiteral("0 SRC ▾"), hdr);
	routingBtn->setCursor(Qt::PointingHandCursor);
	routingBtn->setFixedHeight(20);
	routingBtn->setFont(monoFont(7.0, QFont::Bold));
	routingBtn->setToolTip(tr("Click to assign OBS audio sources to Track %1").arg(m_trackIdx + 1));
	routingBtn->setStyleSheet(
		"QPushButton { color: #b8c2d2; background: #15181f; border: 1px solid #2b313e; border-radius: 3px; "
		"padding: 0 2px; font-size: 7pt; font-weight: bold; }"
		"QPushButton:hover { color: #f1f5f9; background: #1e232d; border-color: #465066; }");
	connect(routingBtn, &QPushButton::clicked, this, &ConsoleBusStrip::showRoutingPopup);
	m_routingBtn = routingBtn;
	hdrLay->addWidget(m_routingBtn);

	root->addWidget(hdr);

	// 2. Live Stereo Meter Bay (centered, tall)
	auto *bay = new QWidget(this);
	bay->setStyleSheet("background: #13151a; border-top: 1px solid #121418; border-bottom: 1px solid #121418;");
	auto *bayLay = new QHBoxLayout(bay);
	bayLay->setContentsMargins(6, 8, 6, 6);
	bayLay->setSpacing(0);

	m_meter = new ConsoleMeter(nullptr, bay);
	bayLay->addWidget(m_meter, 0, Qt::AlignHCenter);
	root->addWidget(bay, 1);

	// 3. Mute Bus button
	auto *btnWrap = new QWidget(this);
	auto *btnLay = new QHBoxLayout(btnWrap);
	btnLay->setContentsMargins(5, 6, 5, 4);
	btnLay->setSpacing(0);

	m_muteBtn = new ConsoleButton(QStringLiteral("MUTE"), ConsoleButton::Role::Mute, btnWrap);
	m_muteBtn->setToolTip(tr("Mute Track %1 bus (does not affect Track 1 / Main)").arg(m_trackIdx + 1));
	connect(m_muteBtn, &QAbstractButton::clicked, this,
		[this](bool checked) { emit busMuteToggled(m_trackIdx, checked); });

	// Right-click MIDI Learn on Bus Mute button
	const QString busMidiId = QStringLiteral("__console_bus_track_%1__").arg(m_trackIdx + 1);
	m_muteBtn->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_muteBtn, &QWidget::customContextMenuRequested, this, [this, busMidiId](const QPoint &pos) {
		auto *midi = ConsoleMidiManager::instance();
		QMenu menu(m_muteBtn);
		if (midi->isLearningTarget(busMidiId, ConsoleMidiTarget::Mute)) {
			QAction *cancelAct = menu.addAction(tr("Cancel MIDI Learn"));
			connect(cancelAct, &QAction::triggered, midi, &ConsoleMidiManager::cancelLearn);
		} else {
			QAction *learnAct = menu.addAction(tr("MIDI Learn Track %1 Mute…").arg(m_trackIdx + 1));
			connect(learnAct, &QAction::triggered, m_muteBtn,
				[midi, busMidiId]() { midi->startLearn(busMidiId, ConsoleMidiTarget::Mute); });
		}
		if (auto binding = midi->bindingFor(busMidiId, ConsoleMidiTarget::Mute)) {
			QAction *clearAct = menu.addAction(tr("Clear MIDI (%1)").arg(binding->displayLabel()));
			connect(clearAct, &QAction::triggered, m_muteBtn,
				[midi, busMidiId]() { midi->clearBinding(busMidiId, ConsoleMidiTarget::Mute); });
		}
		menu.exec(m_muteBtn->mapToGlobal(pos));
	});

	auto *midi = ConsoleMidiManager::instance();
	connect(midi, &ConsoleMidiManager::learnStateChanged, this,
		[this, midi, busMidiId](bool, QString, ConsoleMidiTarget) {
			if (m_muteBtn)
				m_muteBtn->setMidiLearning(midi->isLearningTarget(busMidiId, ConsoleMidiTarget::Mute));
		});
	connect(midi, &ConsoleMidiManager::controlMappedValue, this,
		[this, busMidiId](QString srcId, ConsoleMidiTarget target, float, bool) {
			if (srcId != busMidiId || target != ConsoleMidiTarget::Mute)
				return;
			emit busMuteToggled(m_trackIdx, !m_busMuted);
		});

	btnLay->addWidget(m_muteBtn);
	root->addWidget(btnWrap);

	// 4. Live peak dB readout
	auto *dbWrap = new QWidget(this);
	auto *dbLay = new QHBoxLayout(dbWrap);
	dbLay->setContentsMargins(4, 2, 4, 5);
	m_dbLabel = new QLabel(QStringLiteral("-∞"), dbWrap);
	m_dbLabel->setAlignment(Qt::AlignCenter);
	consoleStyleLabel(m_dbLabel, monoFont(8.0),
			  "color: #c8d0dc; background: #101216; border: 1px solid #232831; border-radius: 3px; padding: 2px 2px;");
	dbLay->addWidget(m_dbLabel);
	root->addWidget(dbWrap);

	// 5. Scribble strip
	m_scribble = new ConsoleScribbleStrip(this);
	m_scribble->setTitle(ConsoleConfig::instance().busTrackName(m_trackIdx));
	m_scribble->setSubtitle(QStringLiteral("Track %1").arg(m_trackIdx + 1));
	m_scribble->setColor(m_busColor);
	m_scribble->setColorClickable(true);
	connect(m_scribble, &ConsoleScribbleStrip::colorChanged, this, [this](const QColor &c) {
		m_busColor = c;
		ConsoleConfig::instance().setBusTrackColor(m_trackIdx, c);
		updateBadgeStyle();
		emit appearanceChanged();
	});
	connect(m_scribble, &ConsoleScribbleStrip::contextMenuRequested, this, &ConsoleBusStrip::showContextMenu);
	m_scribble->installEventFilter(this);
	if (m_trackBadgeLabel)
		m_trackBadgeLabel->installEventFilter(this);
	root->addWidget(m_scribble);

	connect(&m_pollTimer, &QTimer::timeout, this, [this]() {
		float l = m_tapPeakL.exchange(kMinDb, std::memory_order_relaxed);
		float r = m_tapPeakR.exchange(kMinDb, std::memory_order_relaxed);
		if (l > kMinDb || r > kMinDb) {
			m_meter->setManualPeakDb(l, r);
			float pk = std::max(l, r);
			if (m_dbLabel)
				m_dbLabel->setText(QString::number(pk, 'f', 1));
		} else if (m_dbLabel && m_meter->currentPeakDb() <= kMinDb + 0.5f) {
			m_dbLabel->setText(QStringLiteral("-∞"));
		}
	});
}

ConsoleBusStrip::~ConsoleBusStrip()
{
	disconnectTap();
}

void ConsoleBusStrip::connectTap()
{
	if (m_connected)
		return;
	audio_t *audio = obs_get_audio();
	if (audio) {
		m_connected = audio_output_connect(audio, static_cast<size_t>(m_trackIdx), nullptr,
						   &ConsoleBusStrip::audioTapCallback, this);
	}
	if (!m_pollTimer.isActive())
		m_pollTimer.start(33);
}

void ConsoleBusStrip::disconnectTap()
{
	m_pollTimer.stop();
	if (m_connected) {
		audio_t *audio = obs_get_audio();
		if (audio) {
			audio_output_disconnect(audio, static_cast<size_t>(m_trackIdx),
						&ConsoleBusStrip::audioTapCallback, this);
		}
		m_connected = false;
	}
}

void ConsoleBusStrip::setActive(bool active)
{
	m_active = active;
	setVisible(active);
	if (active) {
		connectTap();
		refreshSourceCount();
	} else {
		disconnectTap();
	}
}

void ConsoleBusStrip::audioTapCallback(void *param, size_t, struct audio_data *data)
{
	auto *self = static_cast<ConsoleBusStrip *>(param);
	if (!data || data->frames == 0)
		return;

	auto channelPeakDb = [&](const uint8_t *plane) -> float {
		if (!plane)
			return kMinDb;
		const auto *samples = reinterpret_cast<const float *>(plane);
		float peak = 0.0f;
		for (uint32_t i = 0; i < data->frames; ++i) {
			float v = std::abs(samples[i]);
			if (v > peak)
				peak = v;
		}
		if (peak <= 1e-6f)
			return kMinDb;
		return std::max(kMinDb, 20.0f * std::log10(peak));
	};

	float dbL = channelPeakDb(data->data[0]);
	float dbR = data->data[1] ? channelPeakDb(data->data[1]) : dbL;

	float prevL = self->m_tapPeakL.load(std::memory_order_relaxed);
	while (dbL > prevL && !self->m_tapPeakL.compare_exchange_weak(prevL, dbL, std::memory_order_relaxed)) {}

	float prevR = self->m_tapPeakR.load(std::memory_order_relaxed);
	while (dbR > prevR && !self->m_tapPeakR.compare_exchange_weak(prevR, dbR, std::memory_order_relaxed)) {}
}

void ConsoleBusStrip::updateBadgeStyle()
{
	if (!m_trackBadgeLabel)
		return;
	QColor bg = m_busColor;
	bg.setAlpha(38);
	QColor border = m_busColor;
	border.setAlpha(140);
	consoleStyleLabel(
		m_trackBadgeLabel, monoFont(7.5, QFont::Bold),
		QStringLiteral("color: %1; background: rgba(%2,%3,%4,38); border: 1px solid rgba(%2,%3,%4,140); "
			       "border-radius: 3px; padding: 1px 2px;")
			.arg(m_busColor.lighter(125).name())
			.arg(m_busColor.red())
			.arg(m_busColor.green())
			.arg(m_busColor.blue()));
}

void ConsoleBusStrip::applyOptions(const ConsoleOptions &opts)
{
	const bool compact = (opts.density == ConsoleDensity::Compact);
	setFixedWidth(compact ? 56 : 64);
	m_meter->setMeterStyle(opts.meterStyle);
	update();
}

void ConsoleBusStrip::setHeightMode(bool collapsedInserts, bool ultraShort)
{
	if (m_busHeaderLabel)
		m_busHeaderLabel->setVisible(!collapsedInserts);
	if (m_scribble)
		m_scribble->setUltraShort(ultraShort);
}

void ConsoleBusStrip::setBusMuted(bool muted)
{
	ConsoleMidiManager::instance()->setControlState(QStringLiteral("__console_bus_track_%1__").arg(m_trackIdx + 1), ConsoleMidiTarget::Mute, muted);
	m_busMuted = muted;
	if (m_muteBtn)
		m_muteBtn->setChecked(muted);
	if (m_meter)
		m_meter->setMuted(muted);
}

void ConsoleBusStrip::refreshSourceCount()
{
	if (m_scribble)
		m_scribble->setTitle(ConsoleConfig::instance().busTrackName(m_trackIdx));
	if (!m_routingBtn)
		return;
	struct CountCtx {
		uint32_t bit;
		int count;
	} ctx{1u << m_trackIdx, 0};

	obs_enum_sources(
		[](void *param, obs_source_t *src) {
			if (!src || (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0)
				return true;
			auto *c = static_cast<CountCtx *>(param);
			if (obs_source_get_audio_mixers(src) & c->bit)
				++c->count;
			return true;
		},
		&ctx);

	m_routingBtn->setText(QStringLiteral("%1 SRC ▾").arg(ctx.count));
}

void ConsoleBusStrip::showRoutingPopup()
{
	QMenu menu(this);
	QAction *hdr = menu.addAction(tr("Sources routed to Track %1").arg(m_trackIdx + 1));
	hdr->setEnabled(false);
	menu.addSeparator();

	struct Entry {
		QString name;
		OBSWeakSource weak;
		bool assigned;
	};
	std::vector<Entry> entries;
	const uint32_t bit = 1u << m_trackIdx;

	obs_enum_sources(
		[](void *param, obs_source_t *src) {
			if (!src || (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0)
				return true;
			auto *vec = static_cast<std::vector<Entry> *>(param);
			const char *n = obs_source_get_name(src);
			vec->push_back({QString::fromUtf8(n ? n : ""), OBSGetWeakRef(src), false});
			return true;
		},
		&entries);

	for (auto &e : entries) {
		if (OBSSource src = OBSGetStrongRef(e.weak))
			e.assigned = (obs_source_get_audio_mixers(src) & bit) != 0;
	}
	std::sort(entries.begin(), entries.end(),
		  [](const Entry &a, const Entry &b) { return a.name.toLower() < b.name.toLower(); });

	if (entries.empty()) {
		QAction *none = menu.addAction(tr("No audio sources"));
		none->setEnabled(false);
	} else {
		for (const auto &e : entries) {
			QAction *act = menu.addAction(e.name);
			act->setCheckable(true);
			act->setChecked(e.assigned);
			connect(act, &QAction::toggled, this, [this, weak = e.weak, bit](bool checked) {
				if (OBSSource src = OBSGetStrongRef(weak)) {
					uint32_t m = obs_source_get_audio_mixers(src);
					m = checked ? (m | bit) : (m & ~bit);
					obs_source_set_audio_mixers(src, m);
					refreshSourceCount();
					emit routingChanged();
				}
			});
		}
	}

	QPoint pos = m_routingBtn->mapToGlobal(QPoint(0, m_routingBtn->height() + 2));
	menu.exec(pos);
}

void ConsoleBusStrip::showContextMenu(const QPoint &globalPos)
{
	QMenu menu(this);
	QAction *renameAct = menu.addAction(tr("Rename Bus…"));
	connect(renameAct, &QAction::triggered, this, [this]() {
		bool ok = false;
		const QString cur = ConsoleConfig::instance().busTrackName(m_trackIdx);
		QString next = QInputDialog::getText(this, tr("Rename Bus"),
						     tr("Name for OBS Track %1:").arg(m_trackIdx + 1),
						     QLineEdit::Normal, cur, &ok)
				       .trimmed();
		if (ok) {
			ConsoleConfig::instance().setBusTrackName(m_trackIdx, next);
			m_scribble->setTitle(ConsoleConfig::instance().busTrackName(m_trackIdx));
			emit appearanceChanged();
		}
	});

	QAction *colorAct = menu.addAction(tr("Change Bus Color…"));
	connect(colorAct, &QAction::triggered, m_scribble, &ConsoleScribbleStrip::showColorPicker);

	menu.addSeparator();

	QAction *hideAct = menu.addAction(tr("Hide Track %1 Bus").arg(m_trackIdx + 1));
	connect(hideAct, &QAction::triggered, this, [this]() { emit hideRequested(m_trackIdx); });

	menu.exec(globalPos);
}

bool ConsoleBusStrip::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::ToolTip && (watched == m_scribble || watched == m_trackBadgeLabel)) {
		auto *he = static_cast<QHelpEvent *>(event);
		QToolTip::showText(he->globalPos(),
				   ConsoleConfig::instance().obsTrackTooltipHtml(m_trackIdx, m_busMuted),
				   qobject_cast<QWidget *>(watched));
		return true;
	}
	return QFrame::eventFilter(watched, event);
}

void ConsoleBusStrip::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	QLinearGradient bg(r.topLeft(), r.bottomLeft());
	bg.setColorAt(0.0, QColor("#22262f"));
	bg.setColorAt(0.45, QColor("#1b1e25"));
	bg.setColorAt(1.0, QColor("#16191f"));

	p.setPen(QPen(QColor("#323947"), 1.0));
	p.setBrush(bg);
	p.drawRoundedRect(r, 5.0, 5.0);
}

/* ============================================================================
 * ConsoleGearButton
 * ========================================================================== */

ConsoleGearButton::ConsoleGearButton(QWidget *parent) : QAbstractButton(parent)
{
	setCursor(Qt::PointingHandCursor);
	setAttribute(Qt::WA_Hover);
	setToolTip(tr("Console Options"));
	setFixedSize(28, 28);
}

void ConsoleGearButton::setAccentColor(const QColor &color)
{
	m_accent = color;
	update();
}

void ConsoleGearButton::setPopupOpen(bool open)
{
	m_popupOpen = open;
	update();
}

void ConsoleGearButton::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	const bool active = m_popupOpen || underMouse();

	QLinearGradient bg(r.topLeft(), r.bottomLeft());
	bg.setColorAt(0.0, active ? QColor("#2b313d") : QColor("#252a34"));
	bg.setColorAt(1.0, active ? QColor("#212630") : QColor("#1c2028"));

	p.setPen(QPen(active ? m_accent : QColor("#343b48"), 1.0));
	p.setBrush(bg);
	p.drawRoundedRect(r, 6.0, 6.0);

	// Crisp vector gear icon (8 teeth + center ring)
	p.translate(width() / 2.0, height() / 2.0);
	QColor iconColor = active ? m_accent : QColor("#b2bac7");
	p.setPen(QPen(iconColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);

	// Outer gear ring + 8 teeth
	const qreal rInner = 4.6;
	const qreal rOuter = 6.7;
	for (int i = 0; i < 8; ++i) {
		const qreal a = i * M_PI / 4.0;
		p.drawLine(QPointF(rInner * std::cos(a), rInner * std::sin(a)),
			   QPointF(rOuter * std::cos(a), rOuter * std::sin(a)));
	}
	p.drawEllipse(QPointF(0, 0), 4.6, 4.6);
	p.drawEllipse(QPointF(0, 0), 2.0, 2.0);
}

/* ============================================================================
 * ConsoleOptionsPopup
 * ========================================================================== */

ConsoleOptionsPopup::ConsoleOptionsPopup(const ConsoleOptions &initial, QWidget *parent)
	: QFrame(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
	  m_options(initial)
{
	setAttribute(Qt::WA_TranslucentBackground);
	setFixedWidth(226);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(10, 10, 10, 10);
	root->setSpacing(7);

	auto addSection = [&](const QString &title, std::initializer_list<QAbstractButton *> btns) {
		auto *lbl = new QLabel(title.toUpper(), this);
		consoleStyleLabel(lbl, uiFont(8.0, QFont::Bold),
				  "color: #7c8594; background: transparent;");
		root->addWidget(lbl);

		auto *well = new QFrame(this);
		well->setStyleSheet("background: #111317; border: 1px solid #2a2f38; border-radius: 5px;");
		auto *row = new QHBoxLayout(well);
		row->setContentsMargins(2, 2, 2, 2);
		row->setSpacing(2);
		for (auto *b : btns)
			row->addWidget(b);
		root->addWidget(well);
	};

	m_standardBtn = new ConsolePopupOptionButton(tr("Standard"), this);
	m_compactBtn = new ConsolePopupOptionButton(tr("Compact"), this);
	addSection(tr("Strip Width"), {m_standardBtn, m_compactBtn});

	m_ledBtn = new ConsolePopupOptionButton(tr("LED"), this);
	m_smoothBtn = new ConsolePopupOptionButton(tr("Smooth"), this);
	addSection(tr("Meter Style"), {m_ledBtn, m_smoothBtn});

	m_blueBtn = new ConsolePopupOptionButton(tr("Blue"), this);
	m_amberBtn = new ConsolePopupOptionButton(tr("Amber"), this);
	m_emeraldBtn = new ConsolePopupOptionButton(tr("Green"), this);
	addSection(tr("Accent Color"), {m_blueBtn, m_amberBtn, m_emeraldBtn});

	for (int i = 0; i < 5; ++i) {
		const int trackIdx = i + 1;
		auto *b = new ConsolePopupOptionButton(QString::number(trackIdx + 1), this);
		b->setToolTip(tr("Show/Hide OBS Track %1 bus strip").arg(trackIdx + 1));
		connect(b, &QAbstractButton::clicked, this, [this, trackIdx]() {
			m_options.visibleBusTracks ^= (1u << trackIdx);
			updateButtonStates();
			emit optionsChanged(m_options);
		});
		m_busTrackBtns[i] = b;
	}
	addSection(tr("Bus Tracks (2–6)"),
		   {m_busTrackBtns[0], m_busTrackBtns[1], m_busTrackBtns[2], m_busTrackBtns[3], m_busTrackBtns[4]});

	auto bind = [&](QAbstractButton *btn, auto apply) {
		connect(btn, &QAbstractButton::clicked, this, [this, apply]() {
			apply();
			updateButtonStates();
			emit optionsChanged(m_options);
		});
	};

	bind(m_standardBtn, [this]() { m_options.density = ConsoleDensity::Standard; });
	bind(m_compactBtn, [this]() { m_options.density = ConsoleDensity::Compact; });
	bind(m_ledBtn, [this]() { m_options.meterStyle = ConsoleMeterStyle::SegmentedLED; });
	bind(m_smoothBtn, [this]() { m_options.meterStyle = ConsoleMeterStyle::Smooth; });
	bind(m_blueBtn, [this]() { m_options.accent = ConsoleAccent::Blue; });
	bind(m_amberBtn, [this]() { m_options.accent = ConsoleAccent::Amber; });
	bind(m_emeraldBtn, [this]() { m_options.accent = ConsoleAccent::Emerald; });

	// MIDI Controller section
	auto *sep = new QFrame(this);
	sep->setFixedHeight(1);
	sep->setStyleSheet("background: #2a2f38;");
	root->addWidget(sep);

	auto *midiLbl = new QLabel(tr("MIDI CONTROLLER"), this);
	consoleStyleLabel(midiLbl, uiFont(8.0, QFont::Bold),
			  "color: #7c8594; background: transparent;");
	root->addWidget(midiLbl);

	m_midiDeviceCombo = new QComboBox(this);
	m_midiDeviceCombo->setStyleSheet(
		"QComboBox { background: #111317; color: #edf0f5; border: 1px solid #2a2f38; border-radius: 4px; "
		"padding: 3px 6px; font-size: 11px; }"
		"QComboBox QAbstractItemView { background: #1b1f26; color: #edf0f5; selection-background-color: #2b313d; }");
	connect(m_midiDeviceCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		if (idx < 0)
			return;
		QString dev = m_midiDeviceCombo->itemData(idx).toString();
		ConsoleMidiManager::instance()->setSelectedDevice(dev);
	});
	root->addWidget(m_midiDeviceCombo);

	m_midiChannelCombo = new QComboBox(this);
	m_midiChannelCombo->setStyleSheet(m_midiDeviceCombo->styleSheet());
	m_midiChannelCombo->addItem(tr("All MIDI Channels"), -1);
	for (int ch = 0; ch < 16; ++ch) {
		m_midiChannelCombo->addItem(tr("MIDI Channel %1").arg(ch + 1), ch);
	}
	connect(m_midiChannelCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		if (idx < 0)
			return;
		ConsoleMidiManager::instance()->setSelectedChannel(m_midiChannelCombo->itemData(idx).toInt());
	});
	root->addWidget(m_midiChannelCombo);

	auto *midiFooter = new QHBoxLayout();
	midiFooter->setContentsMargins(0, 0, 0, 0);
	midiFooter->setSpacing(6);

	m_midiStatusLabel = new QLabel(this);
	consoleStyleLabel(m_midiStatusLabel, uiFont(9.5),
			  "color: #8c95a6; background: transparent;");

	m_midiClearBtn = new ConsolePopupOptionButton(tr("Clear All"), this);
	m_midiClearBtn->setCheckable(false);
	m_midiClearBtn->setFixedWidth(64);
	connect(m_midiClearBtn, &QAbstractButton::clicked, this, []() {
		ConsoleMidiManager::instance()->clearAllBindings();
	});

	midiFooter->addWidget(m_midiStatusLabel, 1);
	midiFooter->addWidget(m_midiClearBtn, 0);
	root->addLayout(midiFooter);

	// Hidden Tracks section (individual per-track unhide + Unhide All)
	auto *sep2 = new QFrame(this);
	sep2->setFixedHeight(1);
	sep2->setStyleSheet("background: #2a2f38;");
	root->addWidget(sep2);

	auto *hiddenHdrRow = new QHBoxLayout();
	hiddenHdrRow->setContentsMargins(0, 0, 0, 0);
	hiddenHdrRow->setSpacing(6);

	auto *hiddenLbl = new QLabel(tr("HIDDEN TRACKS"), this);
	consoleStyleLabel(hiddenLbl, uiFont(8.0, QFont::Bold),
			  "color: #7c8594; background: transparent;");

	m_unhideAllBtn = new ConsolePopupOptionButton(tr("Unhide All"), this);
	m_unhideAllBtn->setCheckable(false);
	m_unhideAllBtn->setFixedWidth(68);
	connect(m_unhideAllBtn, &QAbstractButton::clicked, this, &ConsoleOptionsPopup::unhideAllClicked);

	hiddenHdrRow->addWidget(hiddenLbl, 1);
	hiddenHdrRow->addWidget(m_unhideAllBtn, 0);
	root->addLayout(hiddenHdrRow);

	m_hiddenListContainer = new QFrame(this);
	m_hiddenListContainer->setStyleSheet("background: #111317; border: 1px solid #2a2f38; border-radius: 5px;");
	m_hiddenListLayout = new QVBoxLayout(m_hiddenListContainer);
	m_hiddenListLayout->setContentsMargins(3, 3, 3, 3);
	m_hiddenListLayout->setSpacing(2);
	root->addWidget(m_hiddenListContainer);

	connect(ConsoleMidiManager::instance(), &ConsoleMidiManager::devicesChanged, this,
		&ConsoleOptionsPopup::refreshMidiSection);
	connect(ConsoleMidiManager::instance(), &ConsoleMidiManager::bindingsChanged, this,
		&ConsoleOptionsPopup::refreshMidiSection);

	updateButtonStates();
	refreshMidiSection();
}

void ConsoleOptionsPopup::refreshMidiSection()
{
	if (!m_midiDeviceCombo)
		return;
	auto *midi = ConsoleMidiManager::instance();
	QSignalBlocker b(m_midiDeviceCombo);
	m_midiDeviceCombo->clear();
	m_midiDeviceCombo->addItem(tr("All MIDI Devices"), QString());

	const QString selected = midi->selectedDevice();
	int selIdx = 0;
	for (const QString &dev : midi->availableInputDevices()) {
		m_midiDeviceCombo->addItem(dev, dev);
		if (dev == selected) {
			selIdx = m_midiDeviceCombo->count() - 1;
		}
	}
	m_midiDeviceCombo->setCurrentIndex(selIdx);

	if (m_midiChannelCombo) {
		QSignalBlocker bc(m_midiChannelCombo);
		int chIdx = m_midiChannelCombo->findData(midi->selectedChannel());
		m_midiChannelCombo->setCurrentIndex(chIdx >= 0 ? chIdx : 0);
	}

	const int count = midi->bindingCount();
	m_midiStatusLabel->setText(count == 0 ? tr("Right-click control to learn")
					      : tr("%1 MIDI mapping(s)").arg(count));
	m_midiClearBtn->setVisible(count > 0);
}

void ConsoleOptionsPopup::setHiddenTracks(const QList<QPair<QString, QString>> &hiddenTracks)
{
	if (!m_hiddenListLayout)
		return;

	while (QLayoutItem *item = m_hiddenListLayout->takeAt(0)) {
		if (QWidget *w = item->widget()) {
			w->hide();
			w->deleteLater();
		}
		delete item;
	}

	if (hiddenTracks.isEmpty()) {
		auto *emptyLbl = new QLabel(tr("No hidden tracks"), m_hiddenListContainer);
		emptyLbl->setAlignment(Qt::AlignCenter);
		consoleStyleLabel(emptyLbl, uiFont(9.5),
				  "color: #5e6675; background: transparent; border: none; padding: 4px;");
		m_hiddenListLayout->addWidget(emptyLbl);
	} else {
		for (const auto &[uuid, name] : hiddenTracks) {
			auto *btn = new ConsolePopupOptionButton(QStringLiteral("Show: %1").arg(name),
								 m_hiddenListContainer);
			btn->setCheckable(false);
			btn->setToolTip(tr("Click to unhide \"%1\"").arg(name));
			connect(btn, &QAbstractButton::clicked, this,
				[this, id = uuid]() { emit unhideTrackClicked(id); });
			m_hiddenListLayout->addWidget(btn);
		}
	}

	if (m_unhideAllBtn) {
		m_unhideAllBtn->setVisible(!hiddenTracks.isEmpty());
	}
	adjustSize();
}

void ConsoleOptionsPopup::setOptions(const ConsoleOptions &opts)
{
	m_options = opts;
	updateButtonStates();
}

void ConsoleOptionsPopup::updateButtonStates()
{
	m_standardBtn->setChecked(m_options.density == ConsoleDensity::Standard);
	m_compactBtn->setChecked(m_options.density == ConsoleDensity::Compact);
	m_ledBtn->setChecked(m_options.meterStyle == ConsoleMeterStyle::SegmentedLED);
	m_smoothBtn->setChecked(m_options.meterStyle == ConsoleMeterStyle::Smooth);
	m_blueBtn->setChecked(m_options.accent == ConsoleAccent::Blue);
	m_amberBtn->setChecked(m_options.accent == ConsoleAccent::Amber);
	m_emeraldBtn->setChecked(m_options.accent == ConsoleAccent::Emerald);
	for (int i = 0; i < 5; ++i) {
		if (m_busTrackBtns[i]) {
			const uint32_t bit = 1u << (i + 1);
			m_busTrackBtns[i]->setChecked((m_options.visibleBusTracks & bit) != 0);
		}
	}
}

void ConsoleOptionsPopup::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	p.setPen(QPen(QColor("#353c4a"), 1.0));
	p.setBrush(QColor("#1b1f26"));
	p.drawRoundedRect(r, 8.0, 8.0);
}

void ConsoleOptionsPopup::hideEvent(QHideEvent *event)
{
	emit aboutToHide();
	QFrame::hideEvent(event);
}
