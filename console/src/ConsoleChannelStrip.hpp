#pragma once

#include "ConsoleInputRouting.hpp"
#include "ConsoleTheme.hpp"
#include "ConsoleTrackLevel.hpp"

#include <obs.hpp>

#include <QFrame>
#include <QString>
#include <vector>

class ConsoleBusAssignBar;
class ConsoleButton;
class ConsoleFader;
class ConsoleInputSlot;
class ConsoleInserts;
class ConsoleMeter;
class ConsolePanKnob;
class ConsoleScribbleStrip;
class QLabel;

/* Standalone LUNA-style channel strip for a single OBS audio source. */
class ConsoleChannelStrip : public QFrame {
	Q_OBJECT

public:
	explicit ConsoleChannelStrip(obs_source_t *source, const ConsoleOptions &opts, const ConsoleLevel &mainLevel,
				     QWidget *parent = nullptr);
	~ConsoleChannelStrip() override;

	OBSWeakSource weakSource() const { return m_weakSource; }
	QString sourceUuid() const { return m_uuid; }
	QString sourceName() const { return m_sourceName; }

	void setMainLevel(const ConsoleLevel &mainLevel);
	void applyOptions(const ConsoleOptions &opts);
	void refreshBusAppearance();
	void setHeightMode(bool collapsedInserts, bool ultraShort);
	void setCategoryText(const QString &category);
	void setSoloChecked(bool solo);
	bool isSoloChecked() const { return m_soloed; }
	bool isTrackDisabled() const { return m_trackDisabled; }
	void setTrackDisabled(bool disabled);
	bool isTrackHidden() const;
	void setDragPlaceholder(bool placeholder);
	void setDraggingHighlight(bool dragging);

signals:
	void soloToggled(QString uuid, bool solo);
	void dragMoved(QString uuid, QPoint globalPos);
	void dragFinished();
	void moveRequested(QString uuid, int delta);
	void resetOrderRequested();
	void hideRequested(QString uuid, bool hidden);
	void unhideAllRequested();
	void mixersChanged();
	void sourceDestroyed(QString uuid);

protected:
	void paintEvent(QPaintEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

private:
	static void obsVolumeChanged(void *data, calldata_t *params);
	static void obsBalanceChanged(void *data, calldata_t *params);
	static void obsMutedChanged(void *data, calldata_t *params);
	static void obsMonitoringChanged(void *data, calldata_t *params);
	static void obsMixersChanged(void *data, calldata_t *params);
	static void obsUpdated(void *data, calldata_t *params);
	static void obsRenamed(void *data, calldata_t *params);
	static void obsDestroyed(void *data, calldata_t *params);

	void syncFromSource();
	void showLevel();
	void updateDbText();
	void refreshInput();
	void showInputMenu(const QPoint &globalPos);
	void pickInput(const QString &deviceId, ConsoleInputRouting::Channels channels);
	void applyInput(const QString &deviceId, ConsoleInputRouting::Channels channels);
	QString buildSourceTooltipHtml() const;
	void showStripContextMenu(const QPoint &globalPos);

	OBSWeakSource m_weakSource;
	ConsoleTrackLevel m_level;
	OBSFader m_obsFader; // not attached to the source: only converts the track's own level
	QString m_uuid;
	QString m_sourceName;
	std::vector<OBSSignal> m_signals;

	ConsoleOptions m_options;
	QString m_categoryText = QStringLiteral("ACTIVE");
	QColor m_activeScribbleColor = QColor("#38bdf8");
	bool m_muted = false;
	bool m_monitoring = false;
	bool m_soloed = false;
	bool m_trackDisabled = false;
	bool m_draggingHighlight = false;
	bool m_dragPlaceholder = false;
	bool m_pressActive = false;
	bool m_dragStarted = false;
	QPoint m_pressPos;

	ConsoleInputSlot *m_inputSlot = nullptr;
	QLabel *m_insertsHeader = nullptr;
	ConsoleInserts *m_inserts = nullptr;
	ConsolePanKnob *m_panKnob = nullptr;
	ConsoleFader *m_fader = nullptr;
	ConsoleMeter *m_meter = nullptr;
	ConsoleButton *m_muteBtn = nullptr;
	ConsoleButton *m_soloBtn = nullptr;
	ConsoleButton *m_monBtn = nullptr;
	ConsoleBusAssignBar *m_busAssign = nullptr;
	QLabel *m_dbLabel = nullptr;
	ConsoleScribbleStrip *m_scribble = nullptr;
};
