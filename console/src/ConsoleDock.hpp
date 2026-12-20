#pragma once

#include "ConsoleTheme.hpp"

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QFrame>
#include <QPointer>
#include <QString>
#include <QTimer>

#include <array>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class ConsoleBusStrip;
class ConsoleChannelStrip;
class ConsoleGearButton;
class ConsoleMainStrip;
class ConsoleOptionsPopup;
class QHBoxLayout;
class QScrollArea;

/* Standalone Audio Console dock widget registered with obs_frontend_add_dock_by_id. */
class ConsoleDock : public QFrame {
	Q_OBJECT

public:
	explicit ConsoleDock(QWidget *parent = nullptr);
	~ConsoleDock() override;

protected:
	void resizeEvent(QResizeEvent *event) override;
	void showEvent(QShowEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	static void onFrontendEvent(enum obs_frontend_event event, void *data);
	static void obsSourceCreated(void *data, calldata_t *params);
	static void obsSourceRemoved(void *data, calldata_t *params);
	static void obsSourceActivated(void *data, calldata_t *params);
	static void obsSourceDeactivated(void *data, calldata_t *params);

	void reloadSources();
	void addSourceByUuid(const QString &uuid);
	void removeSourceByUuid(const QString &uuid);
	void queueLayoutUpdate();
	void updateStripLayout();
	void updateGlobalSources();
	void updateSceneSources();
	void updateHeightMode();

	void applyOptions(const ConsoleOptions &opts);
	void captureVisibleOrder();
	void handleStripDragMoved(QString uuid, QPoint globalPos);
	void handleStripDragFinished();
	void handleStripMoveRequested(QString uuid, int delta);
	void handleResetOrder();
	void setSourceHidden(const QString &uuid, bool hidden);
	void handleUnhideAll();
	QList<QPair<QString, QString>> hiddenTracksList() const;

	void handleSoloToggled(QString uuid, bool solo);
	void handleMasterMuteToggled(bool muted);
	void handleBusMuteToggled(int trackIdx, bool muted);
	void refreshBusStrips();
	void handleVcaGainChanged(float vcaMul);
	void handleVcaBalanceChanged(float vcaBal);

	void attachWindowLevelFix();

	ConsoleOptions m_options;
	std::vector<QString> m_trackOrder;
	std::unordered_map<QString, QPointer<ConsoleChannelStrip>> m_strips;
	std::unordered_set<QString> m_globalSources;
	std::unordered_set<QString> m_sceneSources;
	std::unordered_set<QString> m_soloedSources;
	std::unordered_map<QString, bool> m_preSoloMute;
	std::unordered_map<QString, bool> m_preMasterMute;

	// VCA Master state
	float m_vcaGain = 1.0f;
	std::unordered_map<QString, float> m_vcaBaseVolume;
	bool m_vcaActive = false;

	std::vector<OBSSignal> m_obsSignals;
	QTimer m_layoutTimer;

	QScrollArea *m_scrollArea = nullptr;
	QWidget *m_stripHost = nullptr;
	QHBoxLayout *m_stripLayout = nullptr;
	ConsoleMainStrip *m_mainStrip = nullptr;
	std::array<ConsoleBusStrip *, 5> m_busStrips = {};
	std::array<std::vector<QString>, 5> m_busMutedSources;
	ConsoleGearButton *m_gearBtn = nullptr;
	ConsoleOptionsPopup *m_optionsPopup = nullptr;

	QPointer<QWidget> m_dragGhost;
	QPointer<ConsoleChannelStrip> m_draggedStrip;
	int m_dragGrabOffsetX = 0;

	bool m_collapsedInserts = false;
	bool m_ultraShort = false;
	bool m_windowFilterInstalled = false;
};
