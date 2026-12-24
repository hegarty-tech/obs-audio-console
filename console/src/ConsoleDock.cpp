#include "ConsoleDock.hpp"

#include "ConsoleChannelStrip.hpp"
#include "ConsoleConfig.hpp"
#include "ConsoleMidi.hpp"
#include "ConsoleWidgets.hpp"

#include <QEvent>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#ifdef __APPLE__
extern void obsConsoleLowerFloatingDockLevel(QWidget *dockWidget);
#endif

namespace {
constexpr int kGlobalSourceTotal = 6;
}

ConsoleDock::ConsoleDock(QWidget *parent) : QFrame(parent)
{
	setObjectName("obsAudioConsoleDock");
	setFrameShape(QFrame::NoFrame);
	setStyleSheet("#obsAudioConsoleDock { background: #16181c; }");
	setMinimumHeight(230);

	m_options = ConsoleConfig::instance().options();
	m_trackOrder = ConsoleConfig::instance().trackOrder();

	auto *root = new QHBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(6);

	m_scrollArea = new QScrollArea(this);
	m_scrollArea->setObjectName("consoleScrollArea");
	m_scrollArea->setFrameShape(QFrame::NoFrame);
	m_scrollArea->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	m_scrollArea->setWidgetResizable(true);
	m_scrollArea->setStyleSheet("QScrollArea#consoleScrollArea { background: transparent; border: none; }"
				    "QWidget#consoleStripHost { background: transparent; }");

	m_stripHost = new QWidget(m_scrollArea);
	m_stripHost->setObjectName("consoleStripHost");
	m_stripLayout = new QHBoxLayout(m_stripHost);
	m_stripLayout->setContentsMargins(0, 0, 0, 0);
	m_stripLayout->setSpacing(3);
	m_stripLayout->setAlignment(Qt::AlignLeft);
	m_scrollArea->setWidget(m_stripHost);

	auto *divider = new QFrame(this);
	divider->setFixedWidth(1);
	divider->setStyleSheet("background: #353c4a; margin-top: 4px; margin-bottom: 4px;");

	m_mainStrip = new ConsoleMainStrip(this);
	m_mainStrip->applyOptions(m_options);
	connect(m_mainStrip, &ConsoleMainStrip::masterMuteToggled, this, &ConsoleDock::handleMasterMuteToggled);
	connect(m_mainStrip, &ConsoleMainStrip::vcaGainChanged, this, [this](float gain) {
		m_mainLevel.volume = gain;
		applyMainLevel();
	});
	connect(m_mainStrip, &ConsoleMainStrip::vcaBalanceChanged, this, [this](float balance) {
		m_mainLevel.balance = balance;
		applyMainLevel();
	});
	m_mainSaveTimer.setSingleShot(true);
	m_mainSaveTimer.setInterval(500);
	connect(&m_mainSaveTimer, &QTimer::timeout, this, &ConsoleDock::saveMain);
	{
		const float deflection = ConsoleConfig::instance().mainDeflection();
		const float balance = ConsoleConfig::instance().mainBalance();
		m_mainStrip->setMasterDeflection(deflection);
		m_mainStrip->setMasterBalance(balance);
		m_mainSaveTimer.stop();
	}

	auto *busRow = new QHBoxLayout();
	busRow->setContentsMargins(0, 0, 0, 0);
	busRow->setSpacing(3);
	// Buses flow right-to-left: Track 6 .. Track 2, with Main Out (Track 1) pinned on the far right
	for (int i = 4; i >= 0; --i) {
		const int trackIdx = i + 1; // OBS Tracks 6..2
		auto *bus = new ConsoleBusStrip(trackIdx, this);
		bus->applyOptions(m_options);
		bus->setActive((m_options.visibleBusTracks & (1u << trackIdx)) != 0);
		connect(bus, &ConsoleBusStrip::busMuteToggled, this, &ConsoleDock::handleBusMuteToggled);
		connect(bus, &ConsoleBusStrip::routingChanged, this, &ConsoleDock::refreshBusStrips);
		connect(bus, &ConsoleBusStrip::appearanceChanged, this, [this]() {
			for (const auto &[id, strip] : m_strips) {
				if (strip)
					strip->refreshBusAppearance();
			}
		});
		connect(bus, &ConsoleBusStrip::hideRequested, this, [this](int idx) {
			ConsoleOptions next = m_options;
			next.visibleBusTracks &= ~(1u << idx);
			applyOptions(next);
		});
		m_busStrips[i] = bus;
		busRow->addWidget(bus);
	}
	busRow->addWidget(m_mainStrip);

	auto *gearCol = new QVBoxLayout();
	gearCol->setContentsMargins(2, 0, 0, 0);
	gearCol->setSpacing(0);
	m_gearBtn = new ConsoleGearButton(this);
	m_gearBtn->setAccentColor(consoleAccentColor(m_options.accent));
	gearCol->addWidget(m_gearBtn, 0, Qt::AlignTop | Qt::AlignRight);
	gearCol->addStretch(1);

	m_optionsPopup = new ConsoleOptionsPopup(m_options, this);
	connect(m_optionsPopup, &ConsoleOptionsPopup::optionsChanged, this, &ConsoleDock::applyOptions);
	connect(m_optionsPopup, &ConsoleOptionsPopup::unhideTrackClicked, this,
		[this](QString uuid) { setSourceHidden(uuid, false); });
	connect(m_optionsPopup, &ConsoleOptionsPopup::unhideAllClicked, this, &ConsoleDock::handleUnhideAll);
	connect(m_optionsPopup, &ConsoleOptionsPopup::aboutToHide, this, [this]() { m_gearBtn->setPopupOpen(false); });
	connect(m_gearBtn, &QAbstractButton::clicked, this, [this]() {
		if (m_optionsPopup->isVisible()) {
			m_optionsPopup->hide();
			return;
		}
		m_optionsPopup->setOptions(m_options);
		m_optionsPopup->refreshMidiSection();
		m_optionsPopup->setHiddenTracks(hiddenTracksList());
		m_optionsPopup->adjustSize();
		QPoint pos = m_gearBtn->mapToGlobal(
			QPoint(m_gearBtn->width() - m_optionsPopup->width(), m_gearBtn->height() + 4));
		if (QScreen *scr = QGuiApplication::screenAt(m_gearBtn->mapToGlobal(m_gearBtn->rect().center()))) {
			const QRect avail = scr->availableGeometry();
			const int pw = m_optionsPopup->width();
			const int ph = m_optionsPopup->height();
			if (pos.y() + ph > avail.bottom()) {
				const int aboveY = m_gearBtn->mapToGlobal(QPoint(0, 0)).y() - ph - 4;
				pos.setY(aboveY >= avail.top() ? aboveY : std::max(avail.top() + 4, avail.bottom() - ph - 4));
			}
			if (pos.x() + pw > avail.right())
				pos.setX(avail.right() - pw - 4);
			if (pos.x() < avail.left())
				pos.setX(avail.left() + 4);
		}
		m_optionsPopup->move(pos);
		m_gearBtn->setPopupOpen(true);
		m_optionsPopup->show();
	});

	root->addWidget(m_scrollArea, 1);
	root->addWidget(divider);
	root->addLayout(busRow);
	root->addLayout(gearCol);

	m_layoutTimer.setSingleShot(true);
	connect(&m_layoutTimer, &QTimer::timeout, this, &ConsoleDock::updateStripLayout);

	// Connect OBS global signals
	signal_handler_t *sh = obs_get_signal_handler();
	m_obsSignals.emplace_back(sh, "source_create", obsSourceCreated, this);
	m_obsSignals.emplace_back(sh, "source_remove", obsSourceRemoved, this);
	m_obsSignals.emplace_back(sh, "source_destroy", obsSourceRemoved, this);
	m_obsSignals.emplace_back(sh, "source_activate", obsSourceActivated, this);
	m_obsSignals.emplace_back(sh, "source_deactivate", obsSourceDeactivated, this);
	m_obsSignals.emplace_back(sh, "source_audio_activate", obsSourceActivated, this);
	m_obsSignals.emplace_back(sh, "source_audio_deactivate", obsSourceDeactivated, this);

	obs_frontend_add_event_callback(onFrontendEvent, this);

	// Initialize CoreMIDI manager
	ConsoleMidiManager::instance();

	updateGlobalSources();
	reloadSources();
}

ConsoleDock::~ConsoleDock()
{
	obs_frontend_remove_event_callback(onFrontendEvent, this);
	m_obsSignals.clear();
}

void ConsoleDock::attachWindowLevelFix()
{
#ifdef __APPLE__
	QWidget *top = window();
	if (top && top != this && !m_windowFilterInstalled) {
		top->installEventFilter(this);
		m_windowFilterInstalled = true;
	}
	obsConsoleLowerFloatingDockLevel(this);
#endif
}

void ConsoleDock::showEvent(QShowEvent *event)
{
	QFrame::showEvent(event);
	updateHeightMode();
	QTimer::singleShot(0, this, [this]() { attachWindowLevelFix(); });
}

bool ConsoleDock::eventFilter(QObject *watched, QEvent *event)
{
#ifdef __APPLE__
	if (event->type() == QEvent::Show || event->type() == QEvent::WindowActivate ||
	    event->type() == QEvent::WinIdChange || event->type() == QEvent::ZOrderChange) {
		QTimer::singleShot(0, this, [this]() { obsConsoleLowerFloatingDockLevel(this); });
	}
#endif
	return QFrame::eventFilter(watched, event);
}

void ConsoleDock::resizeEvent(QResizeEvent *event)
{
	QFrame::resizeEvent(event);
	updateHeightMode();
}

void ConsoleDock::updateHeightMode()
{
	const int h = height();
	if (h <= 0)
		return;
	const bool collapsed = (h < 400);
	const bool ultra = (h < 285);
	if (collapsed == m_collapsedInserts && ultra == m_ultraShort)
		return;
	m_collapsedInserts = collapsed;
	m_ultraShort = ultra;

	if (m_mainStrip)
		m_mainStrip->setHeightMode(collapsed, ultra);
	for (ConsoleBusStrip *bus : m_busStrips) {
		if (bus)
			bus->setHeightMode(collapsed, ultra);
	}
	for (const auto &[id, strip] : m_strips) {
		if (strip)
			strip->setHeightMode(collapsed, ultra);
	}
}

void ConsoleDock::onFrontendEvent(enum obs_frontend_event event, void *data)
{
	auto *self = static_cast<ConsoleDock *>(data);
	if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP)
		self->m_sourcesReady = false;
	else if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED || event == OBS_FRONTEND_EVENT_FINISHED_LOADING)
		self->m_sourcesReady = true;
	else if (event == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		if (self->m_mainSaveTimer.isActive())
			self->saveMain();
		ConsoleMidiManager::instance()->clearAllControlStates();
	}

	if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED || event == OBS_FRONTEND_EVENT_FINISHED_LOADING ||
	    event == OBS_FRONTEND_EVENT_PROFILE_CHANGED) {
		QMetaObject::invokeMethod(
			self,
			[self]() {
				self->updateGlobalSources();
				self->reloadSources();
				self->refreshBusStrips();
			},
			Qt::QueuedConnection);
	} else if (event == OBS_FRONTEND_EVENT_SCENE_CHANGED || event == OBS_FRONTEND_EVENT_TRANSITION_STOPPED) {
		QMetaObject::invokeMethod(self, [self]() { self->queueLayoutUpdate(); }, Qt::QueuedConnection);
	}
}

void ConsoleDock::obsSourceCreated(void *data, calldata_t *params)
{
	obs_source_t *src = static_cast<obs_source_t *>(calldata_ptr(params, "source"));
	if (!src || (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0)
		return;
	const char *u = obs_source_get_uuid(src);
	if (!u || !*u)
		return;
	auto *self = static_cast<ConsoleDock *>(data);
	QString uuid = QString::fromUtf8(u);
	QMetaObject::invokeMethod(self, [self, uuid]() { self->addSourceByUuid(uuid); }, Qt::QueuedConnection);
}

void ConsoleDock::obsSourceRemoved(void *data, calldata_t *params)
{
	obs_source_t *src = static_cast<obs_source_t *>(calldata_ptr(params, "source"));
	if (!src)
		return;
	const char *u = obs_source_get_uuid(src);
	if (!u || !*u)
		return;
	auto *self = static_cast<ConsoleDock *>(data);
	QString uuid = QString::fromUtf8(u);
	QMetaObject::invokeMethod(self, [self, uuid]() { self->removeSourceByUuid(uuid); }, Qt::QueuedConnection);
}

void ConsoleDock::obsSourceActivated(void *data, calldata_t *params)
{
	obs_source_t *src = static_cast<obs_source_t *>(calldata_ptr(params, "source"));
	if (!src || (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0)
		return;
	auto *self = static_cast<ConsoleDock *>(data);
	QMetaObject::invokeMethod(self, [self]() { self->queueLayoutUpdate(); }, Qt::QueuedConnection);
}

void ConsoleDock::obsSourceDeactivated(void *data, calldata_t *params)
{
	obs_source_t *src = static_cast<obs_source_t *>(calldata_ptr(params, "source"));
	if (!src || (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0)
		return;
	auto *self = static_cast<ConsoleDock *>(data);
	QMetaObject::invokeMethod(self, [self]() { self->queueLayoutUpdate(); }, Qt::QueuedConnection);
}

void ConsoleDock::updateGlobalSources()
{
	m_globalSources.clear();
	for (int i = 1; i <= kGlobalSourceTotal; ++i) {
		OBSSourceAutoRelease src = obs_get_output_source(i);
		if (src) {
			const char *u = obs_source_get_uuid(src);
			if (u && *u)
				m_globalSources.insert(QString::fromUtf8(u));
		}
	}
}

void ConsoleDock::updateSceneSources()
{
	m_sceneSources.clear();
	OBSSourceAutoRelease curSceneSrc = obs_frontend_get_current_scene();
	if (!curSceneSrc)
		return;

	struct WalkCtx {
		std::unordered_set<QString> *out;
		std::unordered_set<obs_scene_t *> visited;
		std::function<void(obs_scene_t *)> walk;
	} ctx{&m_sceneSources, {}, {}};

	ctx.walk = [&ctx](obs_scene_t *scene) {
		if (!scene || !ctx.visited.insert(scene).second)
			return;
		obs_scene_enum_items(
			scene,
			[](obs_scene_t *, obs_sceneitem_t *item, void *param) -> bool {
				if (!item || !obs_sceneitem_visible(item))
					return true;
				auto *c = static_cast<WalkCtx *>(param);
				obs_source_t *src = obs_sceneitem_get_source(item);
				if (!src)
					return true;

				if ((obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) != 0) {
					const char *u = obs_source_get_uuid(src);
					if (u && *u)
						c->out->insert(QString::fromUtf8(u));
				}

				if (obs_scene_t *nested = obs_scene_from_source(src)) {
					c->walk(nested);
				} else if (obs_scene_t *grp = obs_group_from_source(src)) {
					c->walk(grp);
				}
				return true;
			},
			&ctx);
	};

	if (obs_scene_t *rootScene = obs_scene_from_source(curSceneSrc)) {
		ctx.walk(rootScene);
	}
}

void ConsoleDock::reloadSources()
{
	for (const auto &[id, strip] : m_strips) {
		ConsoleMidiManager::instance()->clearControlStates(id);
		if (strip)
			strip->deleteLater();
	}
	m_strips.clear();
	m_soloedSources.clear();
	m_preSoloMute.clear();
	m_preMasterMute.clear();

	obs_enum_sources(
		[](void *param, obs_source_t *src) -> bool {
			auto *self = static_cast<ConsoleDock *>(param);
			if ((obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0)
				return true;
			const char *u = obs_source_get_uuid(src);
			if (u && *u)
				self->addSourceByUuid(QString::fromUtf8(u));
			return true;
		},
		this);

	queueLayoutUpdate();
}

void ConsoleDock::addSourceByUuid(const QString &uuid)
{
	// A source being loaded gets its saved level only after it is created; wait for the reload
	if (!m_sourcesReady || m_strips.count(uuid) > 0)
		return;
	OBSSourceAutoRelease src = obs_get_source_by_uuid(uuid.toUtf8().constData());
	if (!src || (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0)
		return;

	auto *strip = new ConsoleChannelStrip(src, m_options, m_mainLevel, m_stripHost);
	strip->setHeightMode(m_collapsedInserts, m_ultraShort);

	connect(strip, &ConsoleChannelStrip::soloToggled, this, &ConsoleDock::handleSoloToggled);
	connect(strip, &ConsoleChannelStrip::dragMoved, this, &ConsoleDock::handleStripDragMoved);
	connect(strip, &ConsoleChannelStrip::dragFinished, this, &ConsoleDock::handleStripDragFinished);
	connect(strip, &ConsoleChannelStrip::moveRequested, this, &ConsoleDock::handleStripMoveRequested);
	connect(strip, &ConsoleChannelStrip::resetOrderRequested, this, &ConsoleDock::handleResetOrder);
	connect(strip, &ConsoleChannelStrip::hideRequested, this, &ConsoleDock::setSourceHidden);
	connect(strip, &ConsoleChannelStrip::unhideAllRequested, this, &ConsoleDock::handleUnhideAll);
	connect(strip, &ConsoleChannelStrip::mixersChanged, this, &ConsoleDock::refreshBusStrips);
	connect(strip, &ConsoleChannelStrip::sourceDestroyed, this, &ConsoleDock::removeSourceByUuid);

	m_strips[uuid] = strip;
	queueLayoutUpdate();
}

void ConsoleDock::removeSourceByUuid(const QString &uuid)
{
	auto it = m_strips.find(uuid);
	if (it != m_strips.end()) {
		if (it->second) {
			m_stripLayout->removeWidget(it->second);
			it->second->deleteLater();
		}
		m_strips.erase(it);
	}
	ConsoleMidiManager::instance()->clearControlStates(uuid);
	m_soloedSources.erase(uuid);
	m_preSoloMute.erase(uuid);
	m_preMasterMute.erase(uuid);
}

void ConsoleDock::queueLayoutUpdate()
{
	if (!m_layoutTimer.isActive())
		m_layoutTimer.start(0);
}

void ConsoleDock::updateStripLayout()
{
	updateGlobalSources();
	updateSceneSources();

	std::vector<ConsoleChannelStrip *> list;
	list.reserve(m_strips.size());
	for (const auto &[id, strip] : m_strips) {
		if (strip)
			list.push_back(strip);
	}

	std::unordered_map<QString, int> orderPos;
	for (int i = 0; i < static_cast<int>(m_trackOrder.size()); ++i)
		orderPos[m_trackOrder[i]] = i;

	std::sort(list.begin(), list.end(), [&](ConsoleChannelStrip *a, ConsoleChannelStrip *b) {
		auto itA = orderPos.find(a->sourceUuid());
		auto itB = orderPos.find(b->sourceUuid());
		const bool hasA = (itA != orderPos.end());
		const bool hasB = (itB != orderPos.end());
		if (hasA && hasB)
			return itA->second < itB->second;
		if (hasA != hasB)
			return hasA;
		const bool globA = m_globalSources.count(a->sourceUuid()) > 0;
		const bool globB = m_globalSources.count(b->sourceUuid()) > 0;
		if (globA != globB)
			return globA;
		return a->sourceName().toLower() < b->sourceName().toLower();
	});

	int idx = 0;
	for (ConsoleChannelStrip *strip : list) {
		OBSSource src = OBSGetStrongRef(strip->weakSource());
		if (!src) {
			strip->hide();
			continue;
		}
		const bool isGlobal = m_globalSources.count(strip->sourceUuid()) > 0;
		const bool inScene = m_sceneSources.count(strip->sourceUuid()) > 0;
		const bool isHidden = strip->isTrackHidden();

		strip->setCategoryText(isGlobal ? QStringLiteral("GLOBAL")
						: (inScene ? QStringLiteral("SCENE") : QStringLiteral("INACTIVE")));

		m_stripLayout->insertWidget(idx++, strip);
		if (!isHidden && (isGlobal || inScene))
			strip->show();
		else
			strip->hide();
	}
	if (m_optionsPopup)
		m_optionsPopup->setHiddenTracks(hiddenTracksList());
	refreshBusStrips();
}

void ConsoleDock::applyOptions(const ConsoleOptions &opts)
{
	m_options = opts;
	ConsoleConfig::instance().setOptions(opts);
	m_gearBtn->setAccentColor(consoleAccentColor(opts.accent));
	m_mainStrip->applyOptions(opts);
	for (int i = 0; i < 5; ++i) {
		if (ConsoleBusStrip *bus = m_busStrips[i]) {
			const int trackIdx = i + 1;
			bus->applyOptions(opts);
			bus->setActive((opts.visibleBusTracks & (1u << trackIdx)) != 0);
			bus->setHeightMode(m_collapsedInserts, m_ultraShort);
		}
	}
	for (const auto &[id, strip] : m_strips) {
		if (strip)
			strip->applyOptions(opts);
	}
}

void ConsoleDock::captureVisibleOrder()
{
	std::vector<QString> current;
	for (int i = 0; i < m_stripLayout->count(); ++i) {
		if (auto *s = qobject_cast<ConsoleChannelStrip *>(m_stripLayout->itemAt(i)->widget()))
			current.push_back(s->sourceUuid());
	}
	for (const QString &u : m_trackOrder) {
		if (std::find(current.begin(), current.end(), u) == current.end())
			current.push_back(u);
	}
	m_trackOrder = std::move(current);
}

void ConsoleDock::handleStripDragMoved(QString uuid, QPoint globalPos)
{
	auto it = m_strips.find(uuid);
	if (it == m_strips.end() || !it->second)
		return;
	ConsoleChannelStrip *dragged = it->second;
	int curIdx = m_stripLayout->indexOf(dragged);
	if (curIdx < 0)
		return;

	if (!m_dragGhost) {
		QPixmap snap = dragged->grab();
		QColor acc = consoleAccentColor(m_options.accent);
		QPainter p(&snap);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(QPen(acc, 2.0));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(QRectF(1.0, 1.0, dragged->width() - 2.0, dragged->height() - 2.0), 5.0, 5.0);
		p.end();

		auto *ghost = new QLabel(this);
		ghost->setAttribute(Qt::WA_TransparentForMouseEvents);
		ghost->setPixmap(snap);
		ghost->setFixedSize(dragged->size());

		auto *shadow = new QGraphicsDropShadowEffect(ghost);
		shadow->setBlurRadius(22);
		shadow->setOffset(0, 6);
		shadow->setColor(QColor(0, 0, 0, 190));
		ghost->setGraphicsEffect(shadow);

		m_dragGhost = ghost;
		m_draggedStrip = dragged;
		m_dragGrabOffsetX = dragged->mapFromGlobal(globalPos).x();
		dragged->setDragPlaceholder(true);
		ghost->show();
		ghost->raise();
	}

	if (m_dragGhost) {
		QPoint cp = mapFromGlobal(globalPos);
		QPoint scrollTL = m_scrollArea->mapTo(this, QPoint(0, 0));
		int minX = scrollTL.x();
		int maxX = scrollTL.x() + std::max(0, m_scrollArea->width() - m_dragGhost->width());
		int gx = std::clamp(cp.x() - m_dragGrabOffsetX, minX, maxX);
		int gy = std::max(0, scrollTL.y() - 3);
		m_dragGhost->move(gx, gy);
		m_dragGhost->raise();
	}

	const int localX = m_stripHost->mapFromGlobal(globalPos).x();
	int targetIdx = curIdx;
	for (int i = 0; i < m_stripLayout->count(); ++i) {
		auto *w = qobject_cast<ConsoleChannelStrip *>(m_stripLayout->itemAt(i)->widget());
		if (!w || !w->isVisible() || w == dragged)
			continue;
		const int midX = w->geometry().center().x();
		if (i < curIdx && localX < midX) {
			targetIdx = i;
			break;
		}
		if (i > curIdx && localX > midX)
			targetIdx = i;
	}

	if (targetIdx != curIdx) {
		m_stripLayout->removeWidget(dragged);
		m_stripLayout->insertWidget(targetIdx, dragged);
		captureVisibleOrder();
	}
}

void ConsoleDock::handleStripDragFinished()
{
	if (m_dragGhost) {
		m_dragGhost->hide();
		m_dragGhost->deleteLater();
		m_dragGhost = nullptr;
	}
	if (m_draggedStrip) {
		m_draggedStrip->setDragPlaceholder(false);
		m_draggedStrip->setDraggingHighlight(false);
		m_draggedStrip = nullptr;
	}
	captureVisibleOrder();
	ConsoleConfig::instance().setTrackOrder(m_trackOrder);
}

void ConsoleDock::handleStripMoveRequested(QString uuid, int delta)
{
	auto it = m_strips.find(uuid);
	if (it == m_strips.end() || !it->second)
		return;
	ConsoleChannelStrip *strip = it->second;
	int curIdx = m_stripLayout->indexOf(strip);
	if (curIdx < 0)
		return;

	int targetIdx = curIdx + delta;
	while (targetIdx >= 0 && targetIdx < m_stripLayout->count()) {
		if (auto *w = qobject_cast<ConsoleChannelStrip *>(m_stripLayout->itemAt(targetIdx)->widget());
		    w && w->isVisible())
			break;
		targetIdx += delta;
	}
	if (targetIdx < 0 || targetIdx >= m_stripLayout->count() || targetIdx == curIdx)
		return;

	m_stripLayout->removeWidget(strip);
	m_stripLayout->insertWidget(targetIdx, strip);
	captureVisibleOrder();
	ConsoleConfig::instance().setTrackOrder(m_trackOrder);
}

void ConsoleDock::handleResetOrder()
{
	m_trackOrder.clear();
	ConsoleConfig::instance().setTrackOrder(m_trackOrder);
	queueLayoutUpdate();
}

void ConsoleDock::setSourceHidden(const QString &uuid, bool hidden)
{
	auto it = m_strips.find(uuid);
	if (it == m_strips.end() || !it->second)
		return;
	if (OBSSource src = OBSGetStrongRef(it->second->weakSource())) {
		OBSDataAutoRelease priv = obs_source_get_private_settings(src);
		obs_data_set_bool(priv, "mixer_hidden", hidden);
	}
	updateStripLayout();
}

void ConsoleDock::handleUnhideAll()
{
	for (const auto &[id, strip] : m_strips) {
		if (!strip)
			continue;
		if (OBSSource src = OBSGetStrongRef(strip->weakSource())) {
			OBSDataAutoRelease priv = obs_source_get_private_settings(src);
			obs_data_set_bool(priv, "mixer_hidden", false);
		}
	}
	updateStripLayout();
}

QList<QPair<QString, QString>> ConsoleDock::hiddenTracksList() const
{
	QList<QPair<QString, QString>> hidden;
	for (const auto &[id, strip] : m_strips) {
		if (!strip || !strip->isTrackHidden())
			continue;
		hidden.append({id, strip->sourceName()});
	}
	std::sort(hidden.begin(), hidden.end(),
		  [](const auto &a, const auto &b) { return a.second.toLower() < b.second.toLower(); });
	return hidden;
}

void ConsoleDock::handleSoloToggled(QString uuid, bool solo)
{
	if (solo) {
		if (m_soloedSources.empty()) {
			m_preSoloMute.clear();
			for (const auto &[id, strip] : m_strips) {
				if (!strip)
					continue;
				if (OBSSource src = OBSGetStrongRef(strip->weakSource()))
					m_preSoloMute[id] = obs_source_muted(src);
			}
		}
		m_soloedSources.insert(uuid);
	} else {
		m_soloedSources.erase(uuid);
	}

	if (m_soloedSources.empty()) {
		for (const auto &[id, wasMuted] : m_preSoloMute) {
			auto it = m_strips.find(id);
			if (it != m_strips.end() && it->second) {
				if (OBSSource src = OBSGetStrongRef(it->second->weakSource()))
					obs_source_set_muted(src, wasMuted);
			}
		}
		m_preSoloMute.clear();
		return;
	}

	for (const auto &[id, strip] : m_strips) {
		if (!strip)
			continue;
		if (OBSSource src = OBSGetStrongRef(strip->weakSource()))
			obs_source_set_muted(src, m_soloedSources.count(id) == 0);
	}
}

void ConsoleDock::handleMasterMuteToggled(bool muted)
{
	if (muted) {
		m_preMasterMute.clear();
		for (const auto &[id, strip] : m_strips) {
			if (!strip)
				continue;
			if (OBSSource src = OBSGetStrongRef(strip->weakSource())) {
				m_preMasterMute[id] = obs_source_muted(src);
				obs_source_set_muted(src, true);
			}
		}
	} else {
		for (const auto &[id, wasMuted] : m_preMasterMute) {
			auto it = m_strips.find(id);
			if (it != m_strips.end() && it->second) {
				if (OBSSource src = OBSGetStrongRef(it->second->weakSource()))
					obs_source_set_muted(src, wasMuted);
			}
		}
		m_preMasterMute.clear();
	}
	if (m_mainStrip)
		m_mainStrip->setMasterMuted(muted);
}

void ConsoleDock::handleBusMuteToggled(int trackIdx, bool muted)
{
	if (trackIdx < 1 || trackIdx >= MAX_AUDIO_MIXES)
		return;
	const int slot = trackIdx - 1;
	const uint32_t bit = 1u << trackIdx;

	if (muted) {
		m_busMutedSources[slot].clear();
		for (const auto &[id, strip] : m_strips) {
			if (!strip)
				continue;
			if (OBSSource src = OBSGetStrongRef(strip->weakSource())) {
				uint32_t m = obs_source_get_audio_mixers(src);
				if (m & bit) {
					m_busMutedSources[slot].push_back(id);
					obs_source_set_audio_mixers(src, m & ~bit);
				}
			}
		}
	} else {
		for (const QString &id : m_busMutedSources[slot]) {
			auto it = m_strips.find(id);
			if (it != m_strips.end() && it->second) {
				if (OBSSource src = OBSGetStrongRef(it->second->weakSource())) {
					uint32_t m = obs_source_get_audio_mixers(src);
					obs_source_set_audio_mixers(src, m | bit);
				}
			}
		}
		m_busMutedSources[slot].clear();
	}

	if (ConsoleBusStrip *bus = m_busStrips[slot])
		bus->setBusMuted(muted);
	refreshBusStrips();
}

void ConsoleDock::refreshBusStrips()
{
	if (m_mainStrip)
		m_mainStrip->refreshTrackInfo();
	for (ConsoleBusStrip *bus : m_busStrips) {
		if (bus && bus->isVisible())
			bus->refreshSourceCount();
	}
}

void ConsoleDock::applyMainLevel()
{
	for (const auto &[id, strip] : m_strips) {
		if (strip)
			strip->setMainLevel(m_mainLevel);
	}
	m_mainSaveTimer.start();
}

void ConsoleDock::saveMain()
{
	m_mainSaveTimer.stop();
	ConsoleConfig::instance().setMain(m_mainStrip->masterDeflection(), m_mainStrip->masterBalance());
}
