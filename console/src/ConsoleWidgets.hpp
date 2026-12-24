#pragma once

#include "ConsoleTheme.hpp"
#include "ConsoleTrackLevel.hpp"

#include <obs.hpp>

#include <QAbstractButton>
#include <QFrame>
#include <QMutex>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <atomic>

class QLabel;

/* Compact horizontal pan/balance control: "PAN" + readout on the left, metallic rotary dial on the right.
 * Drag vertically (Shift for fine), double-click to center (0.5 in OBS balance). */
class ConsolePanKnob : public QWidget {
	Q_OBJECT

public:
	explicit ConsolePanKnob(QWidget *parent = nullptr);

	// OBS balance: 0.0 (full L) .. 0.5 (center) .. 1.0 (full R)
	float balance() const { return m_balance; }
	void setBalance(float bal, bool emitSignal = false);
	void setAccentColor(const QColor &color);
	void setReadOnly(bool readOnly) { m_readOnly = readOnly; }
	void setMidiLearning(bool learning)
	{
		m_midiLearning = learning;
		update();
	}

	QSize sizeHint() const override { return QSize(74, 34); }
	QSize minimumSizeHint() const override { return QSize(68, 34); }

signals:
	void balanceChanged(float balance);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
	float m_balance = 0.5f;
	QColor m_accent = QColor("#38bdf8");
	bool m_dragging = false;
	bool m_readOnly = false;
	bool m_midiLearning = false;
	qreal m_dragStartY = 0.0;
	float m_dragStartBalance = 0.5f;
};

/* Sculpted LUNA-style vertical console fader + engraved dB scale.
 * Works directly with an obs_fader_t (or read-only master unity mode when fader == nullptr). */
class ConsoleFader : public QWidget {
	Q_OBJECT

public:
	explicit ConsoleFader(obs_fader_t *fader, QWidget *parent = nullptr);

	void setDeflection(float def); // 0.0 .. 1.0
	float deflection() const { return m_deflection; }
	void setMasterStyle(bool master);
	void setInteractive(bool interactive);
	void setCompact(bool compact);
	void setLocked(bool locked);
	void setMidiLearning(bool learning)
	{
		m_midiLearning = learning;
		update();
	}

	QSize sizeHint() const override { return QSize(m_compact ? 42 : 48, 180); }
	QSize minimumSizeHint() const override { return QSize(m_compact ? 40 : 46, 72); }

signals:
	void deflectionChanged(float deflection);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;

private:
	float yToDeflection(qreal y) const;
	qreal deflectionToY(float def) const;
	float dbToDeflection(float db) const;

	obs_fader_t *m_fader = nullptr;
	float m_deflection = 1.0f;
	bool m_masterStyle = false;
	bool m_interactive = false;
	bool m_compact = false;
	bool m_locked = false;
	bool m_dragging = false;
	bool m_midiLearning = false;
	qreal m_lastDragY = 0.0;
};

/* LUNA-style vertical stereo LED / smooth meter with peak-hold ticks and clickable peak/clip LED.
 * Can attach to an obs_source_t via OBSVolMeter, or accept manual dB peaks via setManualPeakDb(). */
class ConsoleMeter : public QWidget {
	Q_OBJECT

public:
	explicit ConsoleMeter(obs_source_t *source = nullptr, QWidget *parent = nullptr);
	~ConsoleMeter() override;

	void setMeterStyle(ConsoleMeterStyle style);
	void setMuted(bool muted);
	void setDecayRate(qreal rate);
	void setPeakMeterType(enum obs_peak_meter_type type);
	void setManualPeakDb(float leftDb, float rightDb);
	/* Show the source at the track's own level, as if Main were at 0 dB and center. */
	void setTrackLevel(const ConsoleLevel &own, const ConsoleLevel &applied);
	float currentPeakDb() const { return std::max(m_currentPeakL, m_currentPeakR); }
	void resetClip();

	QSize sizeHint() const override { return QSize(24, 180); }
	QSize minimumSizeHint() const override { return QSize(22, 72); }

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;

private:
	static void obsVolMeterChanged(void *data, const float magnitude[MAX_AUDIO_CHANNELS],
				       const float peak[MAX_AUDIO_CHANNELS],
				       const float inputPeak[MAX_AUDIO_CHANNELS]);
	static QPointer<QTimer> sharedTimer();

	void onTick();
	float dbToNorm(float db) const;

	OBSVolMeter m_obsVolMeter;
	QMutex m_mutex;
	float m_currentPeakL = -60.0f;
	float m_currentPeakR = -60.0f;
	uint64_t m_lastUpdateNs = 0;
	bool m_mainSilent = false;
	std::array<float, 2> m_trackGainDb = {};
	std::array<float, 2> m_nextGainDb = {}; // for the next audio only, see setTrackLevel()
	std::array<bool, 2> m_sideLost = {};

	float m_displayL = 0.0f;
	float m_displayR = 0.0f;
	float m_peakHoldL = 0.0f;
	float m_peakHoldR = 0.0f;
	uint64_t m_peakHoldTimeL = 0;
	uint64_t m_peakHoldTimeR = 0;
	float m_maxDb = -60.0f;
	bool m_clipped = false;

	ConsoleMeterStyle m_style = ConsoleMeterStyle::SegmentedLED;
	bool m_muted = false;
	qreal m_decayRate = 23.53;
	uint64_t m_lastTickNs = 0;
};

/* Illuminated hardware-style console button (M / S / MON / DIM).
 * Subclasses QAbstractButton so third-party QPushButton QSS rules cannot squash it. */
class ConsoleButton : public QAbstractButton {
	Q_OBJECT

public:
	enum class Role { Mute, Solo, Monitor };

	explicit ConsoleButton(const QString &label, Role role, QWidget *parent = nullptr);

	void setAccentColor(const QColor &color);
	void setMidiLearning(bool learning)
	{
		m_midiLearning = learning;
		update();
	}

	QSize sizeHint() const override { return QSize(24, 22); }
	QSize minimumSizeHint() const override { return QSize(20, 22); }

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	Role m_role;
	QColor m_accent = QColor("#38bdf8");
	bool m_midiLearning = false;
};

/* Bottom scribble strip with source name, category label, and clickable track color bar. */
class ConsoleScribbleStrip : public QWidget {
	Q_OBJECT

public:
	explicit ConsoleScribbleStrip(QWidget *parent = nullptr);

	void setTitle(const QString &title);
	void setSubtitle(const QString &subtitle);
	void setColor(const QColor &color);
	QColor color() const { return m_color; }
	void setColorIndex(int index);
	void setColorClickable(bool clickable) { m_colorClickable = clickable; }
	void setUltraShort(bool ultraShort);
	void showColorPicker();

	QSize sizeHint() const override { return QSize(78, m_ultraShort ? 26 : 36); }
	QSize minimumSizeHint() const override { return QSize(68, m_ultraShort ? 26 : 36); }

signals:
	void colorChanged(const QColor &newColor);
	void contextMenuRequested(const QPoint &globalPos);
	void dragOrderMoved(const QPoint &globalPos);
	void dragOrderFinished();

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

private:
	QString m_title;
	QString m_subtitle;
	QColor m_color = QColor("#38bdf8");
	bool m_colorClickable = true;
	bool m_ultraShort = false;
	bool m_pressActive = false;
	bool m_draggingOrder = false;
	QPoint m_pressGlobalPos;
};

/* Pinned Main Out (Track 1) meter strip for the right edge of Console mode. */
class ConsoleMainStrip : public QFrame {
	Q_OBJECT

public:
	explicit ConsoleMainStrip(QWidget *parent = nullptr);
	~ConsoleMainStrip() override;

	void applyOptions(const ConsoleOptions &opts);
	void setMasterMuted(bool muted);
	void setHeightMode(bool collapsedInserts, bool ultraShort);
	void setMasterDeflection(float def, bool applyAudio = true);
	void setMasterBalance(float bal, bool applyAudio = true);
	float masterDeflection() const { return m_fader->deflection(); }
	float masterBalance() const { return m_panKnob->balance(); }
	void refreshTrackInfo();

signals:
	void masterMuteToggled(bool muted);
	void vcaGainChanged(float gainMultiplier);
	void vcaBalanceChanged(float balance);

protected:
	void paintEvent(QPaintEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	static void audioTapCallback(void *param, size_t mix_idx, struct audio_data *data);

	ConsolePanKnob *m_panKnob = nullptr;
	ConsoleFader *m_fader = nullptr;
	ConsoleMeter *m_meter = nullptr;
	ConsoleButton *m_muteBtn = nullptr;
	ConsoleScribbleStrip *m_scribble = nullptr;
	QLabel *m_dbLabel = nullptr;
	QLabel *m_busHeaderLabel = nullptr;
	QLabel *m_trackBadgeLabel = nullptr;
	QWidget *m_insertsSpacer = nullptr;

	bool m_connected = false;
	std::atomic<float> m_tapPeakL{-60.0f};
	std::atomic<float> m_tapPeakR{-60.0f};
	QTimer m_pollTimer;
};

/* Compact SEND button with 6 color-mapped bus dashes + floating track routing popup. */
class ConsoleBusAssignBar : public QWidget {
	Q_OBJECT

public:
	explicit ConsoleBusAssignBar(QWidget *parent = nullptr);

	void setMixers(uint32_t mask);
	uint32_t mixers() const { return m_mixers; }
	void setSourceName(const QString &name);
	void setAccentColor(const QColor &color);

	QSize sizeHint() const override { return QSize(82, 26); }
	QSize minimumSizeHint() const override { return QSize(68, 26); }

signals:
	void trackToggled(int trackIdx, bool enabled);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	void openPopup();

	uint32_t m_mixers = 0x3Fu;
	QString m_sourceName;
	QColor m_accent = QColor("#38bdf8");
	bool m_hovered = false;
	bool m_popupOpen = false;
};

/* Pure bus meter strip for OBS Tracks 2-6 (live stereo meter, Mute Bus, source routing popup). */
class ConsoleBusStrip : public QFrame {
	Q_OBJECT

public:
	explicit ConsoleBusStrip(int trackIdx, QWidget *parent = nullptr);
	~ConsoleBusStrip() override;

	int trackIndex() const { return m_trackIdx; }
	bool isBusMuted() const { return m_busMuted; }

	void setActive(bool active);
	void applyOptions(const ConsoleOptions &opts);
	void setHeightMode(bool collapsedInserts, bool ultraShort);
	void refreshSourceCount();
	void setBusMuted(bool muted);

signals:
	void busMuteToggled(int trackIdx, bool muted);
	void routingChanged();
	void appearanceChanged();
	void hideRequested(int trackIdx);

protected:
	void paintEvent(QPaintEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	static void audioTapCallback(void *param, size_t mix_idx, struct audio_data *data);
	void connectTap();
	void disconnectTap();
	void showRoutingPopup();
	void showContextMenu(const QPoint &globalPos);
	void updateBadgeStyle();

	int m_trackIdx = 1; // 1..5 -> OBS Track 2..6
	bool m_active = false;
	bool m_busMuted = false;
	bool m_connected = false;
	QColor m_busColor = QColor("#06b6d4");

	QLabel *m_busHeaderLabel = nullptr;
	QLabel *m_trackBadgeLabel = nullptr;
	QAbstractButton *m_routingBtn = nullptr;
	ConsoleMeter *m_meter = nullptr;
	ConsoleButton *m_muteBtn = nullptr;
	QLabel *m_dbLabel = nullptr;
	ConsoleScribbleStrip *m_scribble = nullptr;

	std::atomic<float> m_tapPeakL{-60.0f};
	std::atomic<float> m_tapPeakR{-60.0f};
	QTimer m_pollTimer;
};

/* Simple icon-only gear button (no text) for the top-right corner of Console mode. */
class ConsoleGearButton : public QAbstractButton {
	Q_OBJECT

public:
	explicit ConsoleGearButton(QWidget *parent = nullptr);

	void setAccentColor(const QColor &color);
	void setPopupOpen(bool open);

	QSize sizeHint() const override { return QSize(28, 28); }
	QSize minimumSizeHint() const override { return QSize(28, 28); }

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	QColor m_accent = QColor("#38bdf8");
	bool m_popupOpen = false;
};

/* Floating popup menu for Console options (Strip Width, Meter Style, Accent Color). */
class ConsoleOptionsPopup : public QFrame {
	Q_OBJECT

public:
	explicit ConsoleOptionsPopup(const ConsoleOptions &initial, QWidget *parent = nullptr);

	void setOptions(const ConsoleOptions &opts);
	void refreshMidiSection();
	void setHiddenTracks(const QList<QPair<QString, QString>> &hiddenTracks);
	ConsoleOptions options() const { return m_options; }

signals:
	void optionsChanged(const ConsoleOptions &opts);
	void unhideTrackClicked(QString uuid);
	void unhideAllClicked();
	void aboutToHide();

protected:
	void paintEvent(QPaintEvent *event) override;
	void hideEvent(QHideEvent *event) override;

private:
	void updateButtonStates();

	ConsoleOptions m_options;
	QAbstractButton *m_standardBtn = nullptr;
	QAbstractButton *m_compactBtn = nullptr;
	QAbstractButton *m_ledBtn = nullptr;
	QAbstractButton *m_smoothBtn = nullptr;
	QAbstractButton *m_blueBtn = nullptr;
	QAbstractButton *m_amberBtn = nullptr;
	QAbstractButton *m_emeraldBtn = nullptr;
	std::array<QAbstractButton *, 5> m_busTrackBtns = {};
	class QComboBox *m_midiDeviceCombo = nullptr;
	class QComboBox *m_midiChannelCombo = nullptr;
	QLabel *m_midiStatusLabel = nullptr;
	QAbstractButton *m_midiClearBtn = nullptr;
	QWidget *m_hiddenListContainer = nullptr;
	class QVBoxLayout *m_hiddenListLayout = nullptr;
	QAbstractButton *m_unhideAllBtn = nullptr;
};
