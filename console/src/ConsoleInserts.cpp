#include "ConsoleInserts.hpp"

#include "ConsoleLabelStyle.hpp"
#include "ConsoleMidi.hpp"

#include <obs-frontend-api.h>

#include <QApplication>
#include <QFontDatabase>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMenu>
#include <QPainter>
#include <QScreen>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr const char *kPluginInterfaceButtons[] = {"au_editor", "vst3_open_gui", "open_vst_settings"};

bool isAudioFilter(obs_source_t *filter)
{
	return (obs_source_get_output_flags(filter) & OBS_SOURCE_AUDIO) != 0;
}

QString filterTypeName(obs_source_t *filter)
{
	const char *name = obs_source_get_display_name(obs_source_get_id(filter));
	return QString::fromUtf8(name ? name : obs_source_get_id(filter));
}

class ConsoleFxPillButton : public QAbstractButton {
public:
	ConsoleFxPillButton(int activeCount, int totalCount, const QColor &accent, QWidget *parent = nullptr)
		: QAbstractButton(parent),
		  m_active(activeCount),
		  m_total(totalCount),
		  m_accent(accent)
	{
		setCursor(Qt::PointingHandCursor);
		setAttribute(Qt::WA_Hover);
		setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	}

	QSize sizeHint() const override { return QSize(0, 22); }
	QSize minimumSizeHint() const override { return QSize(0, 22); }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);

		QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
		const bool empty = (m_total == 0);

		if (empty) {
			QPen pen(underMouse() ? m_accent : QColor("#2b313d"), 1.0, Qt::DashLine);
			p.setPen(pen);
			p.setBrush(underMouse() ? QColor("#1b2029") : QColor("#14171d"));
		} else {
			QLinearGradient bg(r.topLeft(), r.bottomLeft());
			bg.setColorAt(0.0, underMouse() ? QColor("#2b3240") : QColor("#242a35"));
			bg.setColorAt(1.0, underMouse() ? QColor("#202632") : QColor("#1b2029"));
			p.setPen(QPen(underMouse() ? m_accent : QColor("#323947"), 1.0));
			p.setBrush(bg);
		}
		p.drawRoundedRect(r, 4.0, 4.0);

		const qreal cy = r.center().y();
		p.setPen(Qt::NoPen);
		p.setBrush(m_active > 0 ? m_accent : QColor("#48505e"));
		p.drawEllipse(QPointF(r.left() + 8.0, cy), 2.4, 2.4);

		QFont fxFont = font();
		fxFont.setPointSizeF(8.5);
		fxFont.setWeight(QFont::DemiBold);
		p.setFont(fxFont);
		p.setPen(empty ? QColor("#7c8594") : QColor("#edf0f5"));
		p.drawText(QRectF(r.left() + 14.0, r.top(), 20.0, r.height()), Qt::AlignLeft | Qt::AlignVCenter,
			   QStringLiteral("FX"));

		if (!empty) {
			QString badge = QStringLiteral("%1/%2").arg(m_active).arg(m_total);
			QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
			mono.setPointSizeF(7.8);
			p.setFont(mono);
			const int bw = std::min(static_cast<int>(r.width() - 46),
						p.fontMetrics().horizontalAdvance(badge) + 7);
			if (bw >= 16) {
				QRectF br(r.left() + 33.0, cy - 7.0, bw, 14.0);
				p.setPen(QPen(QColor("#2b3240"), 1.0));
				p.setBrush(QColor("#11141a"));
				p.drawRoundedRect(br, 3.0, 3.0);
				p.setPen(QColor("#cbd5e1"));
				p.drawText(br, Qt::AlignCenter, badge);
			}
		}

		QFont caretFont = font();
		caretFont.setPointSizeF(7.5);
		p.setFont(caretFont);
		p.setPen(QColor("#7c8594"));
		p.drawText(QRectF(r.right() - 13.0, r.top(), 10.0, r.height()), Qt::AlignCenter, QStringLiteral("▾"));
	}

private:
	int m_active;
	int m_total;
	QColor m_accent;
};

class ConsoleInsertsPopup : public QFrame {
public:
	explicit ConsoleInsertsPopup(QWidget *parent = nullptr)
		: QFrame(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
	{
		setAttribute(Qt::WA_TranslucentBackground);
		setAttribute(Qt::WA_DeleteOnClose);
		setFixedWidth(168);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
		p.setPen(QPen(QColor("#3b4454"), 1.0));
		p.setBrush(QColor("#1b1f27"));
		p.drawRoundedRect(r, 6.0, 6.0);
	}
};

} // namespace

ConsoleInsertButton::ConsoleInsertButton(const QString &text, QWidget *parent) : QAbstractButton(parent)
{
	setText(text);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	setAttribute(Qt::WA_Hover);
	setCursor(Qt::PointingHandCursor);
}

void ConsoleInsertButton::setStyleState(const QColor &accent, SlotKind kind, bool bypassed)
{
	m_accent = accent;
	m_kind = kind;
	m_bypassed = bypassed;
	update();
}

void ConsoleInsertButton::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

	if (m_kind == SlotKind::Placeholder) {
		p.setPen(QPen(QColor(39, 44, 53, 80), 1.0));
		p.setBrush(QColor(18, 21, 26, 80));
		p.drawRoundedRect(r, 3.0, 3.0);
		return;
	}

	if (m_kind == SlotKind::Empty) {
		QPen pen(underMouse() ? QColor("#3c4452") : QColor("#252a33"), 1.0, Qt::DashLine);
		p.setPen(pen);
		p.setBrush(underMouse() ? QColor("#171b22") : QColor("#12151a"));
		p.drawRoundedRect(r, 3.0, 3.0);
		QFont f = font();
		f.setPointSizeF(9.5);
		p.setFont(f);
		p.setPen(underMouse() ? QColor("#b2bac7") : QColor("#464e5c"));
		p.drawText(rect(), Qt::AlignCenter, QStringLiteral("+"));
		return;
	}

	if (m_bypassed) {
		p.setPen(QPen(underMouse() ? QColor("#3a414e") : QColor("#252a33"), 1.0));
		p.setBrush(QColor("#16191f"));
	} else {
		QLinearGradient bg(r.topLeft(), r.bottomLeft());
		bg.setColorAt(0.0, underMouse() ? QColor("#29303d") : QColor("#232934"));
		bg.setColorAt(1.0, underMouse() ? QColor("#202631") : QColor("#1b2029"));
		p.setPen(QPen(underMouse() ? QColor("#444e60") : QColor("#343c4a"), 1.0));
		p.setBrush(bg);
	}
	p.drawRoundedRect(r, 3.0, 3.0);

	const qreal ledY = r.center().y();
	const qreal ledX = r.left() + 7.0;
	p.setPen(Qt::NoPen);
	p.setBrush(m_bypassed ? QColor("#48505e") : m_accent);
	p.drawEllipse(QPointF(ledX, ledY), 2.3, 2.3);

	QFont f = font();
	f.setPointSizeF(8.5);
	f.setStrikeOut(m_bypassed);
	p.setFont(f);
	p.setPen(m_bypassed ? QColor("#677080") : QColor("#edf0f5"));
	QRect textRect(static_cast<int>(r.left() + 13), rect().top(), std::max(8, rect().width() - 16), rect().height());
	QString elided = p.fontMetrics().elidedText(text(), Qt::ElideRight, textRect.width());
	p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, elided);

	if (m_midiLearning) {
		p.setPen(QPen(QColor("#facc15"), 1.6));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(r, 3.0, 3.0);
	}
}

ConsoleInserts::ConsoleInserts(obs_source_t *source, QWidget *parent)
	: QWidget(parent),
	  m_weakSource(OBSGetWeakRef(source))
{
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);

	m_slotLayout = new QVBoxLayout(this);
	m_slotLayout->setContentsMargins(5, 2, 5, 5);
	m_slotLayout->setSpacing(3);
	m_slotLayout->setAlignment(Qt::AlignTop);

	instances().insert(this);

	signal_handler_t *handler = obs_source_get_signal_handler(source);
	m_sourceSignals.emplace_back(handler, "filter_add", obsFiltersChanged, this);
	m_sourceSignals.emplace_back(handler, "filter_remove", obsFiltersChanged, this);
	m_sourceSignals.emplace_back(handler, "reorder_filters", obsFiltersChanged, this);

	auto *midi = ConsoleMidiManager::instance();
	connect(midi, &ConsoleMidiManager::controlMappedValue, this,
		[this](QString targetUuid, ConsoleMidiTarget target, float, bool) {
			if (target != ConsoleMidiTarget::PluginOpen && target != ConsoleMidiTarget::PluginBypass)
				return;
			OBSSource src = OBSGetStrongRef(m_weakSource);
			if (!src)
				return;
			struct MatchCtx {
				QString wantedUuid;
				OBSSource matched;
			} ctx{targetUuid, nullptr};
			obs_source_enum_filters(
				src,
				[](obs_source_t *, obs_source_t *filter, void *param) {
					auto *c = static_cast<MatchCtx *>(param);
					if (c->matched)
						return;
					const char *u = obs_source_get_uuid(filter);
					if (u && c->wantedUuid == QString::fromUtf8(u))
						c->matched = filter;
				},
				&ctx);
			if (!ctx.matched)
				return;
			if (target == ConsoleMidiTarget::PluginOpen) {
				if (!openPluginInterface(ctx.matched))
					showInFilters(ctx.matched);
			} else if (target == ConsoleMidiTarget::PluginBypass) {
				toggleBypass(ctx.matched);
			}
		});
	connect(midi, &ConsoleMidiManager::learnStateChanged, this,
		[this](bool, QString, ConsoleMidiTarget target) {
			if (target == ConsoleMidiTarget::PluginOpen || target == ConsoleMidiTarget::PluginBypass)
				scheduleRefresh();
		});

	refresh();
}

ConsoleInserts::~ConsoleInserts()
{
	instances().erase(this);
	syncHeights();
	m_sourceSignals.clear();
	m_filterSignals.clear();
}

std::set<ConsoleInserts *> &ConsoleInserts::instances()
{
	static std::set<ConsoleInserts *> all;
	return all;
}

void ConsoleInserts::syncHeights()
{
	int rows = 0;
	for (ConsoleInserts *strip : instances()) {
		if (!strip->m_collapsed)
			rows = std::max(rows, strip->m_filterCount + 1);
	}
	for (ConsoleInserts *strip : instances()) {
		if (strip->m_collapsed)
			strip->setPlaceholderCount(0);
		else
			strip->setPlaceholderCount(std::max(0, rows - strip->m_filterCount - 1));
	}
}

void ConsoleInserts::setAccentColor(const QColor &accent)
{
	if (m_accent == accent)
		return;
	m_accent = accent;
	refresh();
}

void ConsoleInserts::setCollapsedMode(bool collapsed)
{
	if (m_collapsed == collapsed)
		return;
	m_collapsed = collapsed;
	m_slotLayout->setContentsMargins(5, m_collapsed ? 4 : 2, 5, m_collapsed ? 4 : 5);
	refresh();
}

void ConsoleInserts::setPlaceholderCount(int count)
{
	while (static_cast<int>(m_placeholders.size()) > count) {
		QWidget *ph = m_placeholders.back();
		m_placeholders.pop_back();
		m_slotLayout->removeWidget(ph);
		ph->deleteLater();
	}
	while (static_cast<int>(m_placeholders.size()) < count) {
		auto *ph = new ConsoleInsertButton(QString(), this);
		ph->setStyleState(m_accent, ConsoleInsertButton::SlotKind::Placeholder);
		ph->setEnabled(false);
		ph->setFocusPolicy(Qt::NoFocus);
		m_slotLayout->addWidget(ph);
		m_placeholders.push_back(ph);
	}
}

void ConsoleInserts::obsFiltersChanged(void *data, calldata_t *)
{
	QMetaObject::invokeMethod(static_cast<ConsoleInserts *>(data), &ConsoleInserts::scheduleRefresh,
				  Qt::QueuedConnection);
}

void ConsoleInserts::scheduleRefresh()
{
	if (m_refreshPending)
		return;
	m_refreshPending = true;
	QMetaObject::invokeMethod(
		this,
		[this]() {
			m_refreshPending = false;
			refresh();
		},
		Qt::QueuedConnection);
}

void ConsoleInserts::refresh()
{
	m_filterSignals.clear();
	m_placeholders.clear();
	m_filterCount = 0;

	while (QLayoutItem *item = m_slotLayout->takeAt(0)) {
		if (QWidget *w = item->widget()) {
			w->hide();
			w->deleteLater();
		}
		delete item;
	}

	OBSSource source = OBSGetStrongRef(m_weakSource);
	if (!source)
		return;

	std::vector<OBSSource> filters;
	obs_source_enum_filters(
		source,
		[](obs_source_t *, obs_source_t *filter, void *param) {
			if (isAudioFilter(filter))
				static_cast<std::vector<OBSSource> *>(param)->emplace_back(filter);
		},
		&filters);

	for (const OBSSource &filter : filters) {
		signal_handler_t *handler = obs_source_get_signal_handler(filter);
		m_filterSignals.emplace_back(handler, "rename", obsFiltersChanged, this);
		m_filterSignals.emplace_back(handler, "enable", obsFiltersChanged, this);
	}

	if (m_collapsed) {
		int activeCount = 0;
		for (const OBSSource &f : filters) {
			if (obs_source_enabled(f))
				++activeCount;
		}
		auto *pill = new ConsoleFxPillButton(activeCount, static_cast<int>(filters.size()), m_accent, this);
		pill->setToolTip(tr("Audio Filters (%1/%2 active) · Click to open").arg(activeCount).arg(filters.size()));
		connect(pill, &QAbstractButton::clicked, this, [this, pill]() { showCollapsedPopup(pill); });
		m_slotLayout->addWidget(pill);
		m_filterCount = static_cast<int>(filters.size());
		syncHeights();
		return;
	}

	auto *midi = ConsoleMidiManager::instance();
	for (const OBSSource &filter : filters) {
		QString name = QString::fromUtf8(obs_source_get_name(filter));
		bool enabled = obs_source_enabled(filter);
		const QString filterUuid = QString::fromUtf8(obs_source_get_uuid(filter));

		auto *btn = new ConsoleInsertButton(name, this);
		btn->setStyleState(m_accent, ConsoleInsertButton::SlotKind::Filled, !enabled);
		btn->setMidiLearning(midi->isLearningTarget(filterUuid, ConsoleMidiTarget::PluginOpen) ||
				     midi->isLearningTarget(filterUuid, ConsoleMidiTarget::PluginBypass));
		btn->setToolTip(QStringLiteral("%1 (%2)%3\nClick to open · Option-click to bypass · Right-click for menu")
					.arg(name, filterTypeName(filter), enabled ? QString() : QStringLiteral(" — Bypassed")));
		btn->setContextMenuPolicy(Qt::CustomContextMenu);

		OBSWeakSource weakFilter = OBSGetWeakRef(filter);
		connect(btn, &QAbstractButton::clicked, this, [this, weakFilter]() { slotClicked(weakFilter); });
		connect(btn, &QWidget::customContextMenuRequested, this,
			[this, btn, weakFilter](const QPoint &pos) { showSlotMenu(weakFilter, btn->mapToGlobal(pos)); });
		m_slotLayout->addWidget(btn);
	}

	auto *addBtn = new ConsoleInsertButton(QStringLiteral("+"), this);
	addBtn->setStyleState(m_accent, ConsoleInsertButton::SlotKind::Empty);
	addBtn->setToolTip(tr("Add Audio Filter"));
	connect(addBtn, &QAbstractButton::clicked, this, [this]() {
		if (OBSSource src = OBSGetStrongRef(m_weakSource))
			obs_frontend_open_source_filters(src);
	});
	m_slotLayout->addWidget(addBtn);

	m_filterCount = static_cast<int>(filters.size());
	syncHeights();
}

void ConsoleInserts::showCollapsedPopup(QWidget *anchor)
{
	OBSSource source = OBSGetStrongRef(m_weakSource);
	if (!source)
		return;

	std::vector<OBSSource> filters;
	obs_source_enum_filters(
		source,
		[](obs_source_t *, obs_source_t *filter, void *param) {
			if (isAudioFilter(filter))
				static_cast<std::vector<OBSSource> *>(param)->emplace_back(filter);
		},
		&filters);

	int activeCount = 0;
	for (const OBSSource &f : filters) {
		if (obs_source_enabled(f))
			++activeCount;
	}

	auto *popup = new ConsoleInsertsPopup(this);
	auto *root = new QVBoxLayout(popup);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(4);

	auto *hdrRow = new QHBoxLayout();
	hdrRow->setContentsMargins(2, 0, 2, 3);
	QFont hdrFont;
	hdrFont.setPointSizeF(7.8);
	hdrFont.setWeight(QFont::Bold);

	auto *titleLbl = new QLabel(QStringLiteral("%1 · FX").arg(QString::fromUtf8(obs_source_get_name(source))).toUpper(),
				    popup);
	consoleStyleLabel(titleLbl, hdrFont,
			  "color: #7c8594; background: transparent;");

	auto *countLbl = new QLabel(QStringLiteral("%1 ON").arg(activeCount), popup);
	consoleStyleLabel(countLbl, hdrFont,
			  "color: #7c8594; background: transparent;");

	hdrRow->addWidget(titleLbl, 1);
	hdrRow->addWidget(countLbl, 0);
	root->addLayout(hdrRow);

	auto *sep = new QFrame(popup);
	sep->setFixedHeight(1);
	sep->setStyleSheet("background: #272d38;");
	root->addWidget(sep);

	for (const OBSSource &filter : filters) {
		QString name = QString::fromUtf8(obs_source_get_name(filter));
		bool enabled = obs_source_enabled(filter);

		auto *btn = new ConsoleInsertButton(name, popup);
		btn->setStyleState(m_accent, ConsoleInsertButton::SlotKind::Filled, !enabled);
		btn->setContextMenuPolicy(Qt::CustomContextMenu);

		OBSWeakSource weakFilter = OBSGetWeakRef(filter);
		connect(btn, &QAbstractButton::clicked, popup, [this, popup, btn, weakFilter]() {
			if (QApplication::keyboardModifiers() & Qt::AltModifier) {
				if (OBSSource f = OBSGetStrongRef(weakFilter)) {
					toggleBypass(f);
					btn->setStyleState(m_accent, ConsoleInsertButton::SlotKind::Filled,
							   !obs_source_enabled(f));
				}
				return;
			}
			popup->close();
			slotClicked(weakFilter);
		});
		connect(btn, &QWidget::customContextMenuRequested, popup,
			[this, popup, btn, weakFilter](const QPoint &pos) {
				QPoint gp = btn->mapToGlobal(pos);
				popup->close();
				showSlotMenu(weakFilter, gp);
			});
		root->addWidget(btn);
	}

	auto *addBtn = new ConsoleInsertButton(QStringLiteral("+"), popup);
	addBtn->setStyleState(m_accent, ConsoleInsertButton::SlotKind::Empty);
	connect(addBtn, &QAbstractButton::clicked, popup, [this, popup]() {
		popup->close();
		if (OBSSource src = OBSGetStrongRef(m_weakSource))
			obs_frontend_open_source_filters(src);
	});
	root->addWidget(addBtn);

	popup->adjustSize();
	QPoint pos = anchor->mapToGlobal(QPoint(0, anchor->height() + 4));
	if (QScreen *screen = QGuiApplication::screenAt(pos)) {
		QRect avail = screen->availableGeometry();
		if (pos.y() + popup->height() > avail.bottom())
			pos.setY(anchor->mapToGlobal(QPoint(0, 0)).y() - popup->height() - 4);
		if (pos.x() + popup->width() > avail.right())
			pos.setX(avail.right() - popup->width());
	}
	popup->move(pos);
	popup->show();
}

void ConsoleInserts::slotClicked(OBSWeakSource weakFilter)
{
	OBSSource filter = OBSGetStrongRef(weakFilter);
	if (!filter)
		return;
	if (QApplication::keyboardModifiers() & Qt::AltModifier) {
		toggleBypass(filter);
		return;
	}
	if (!openPluginInterface(filter))
		showInFilters(filter);
}

void ConsoleInserts::showSlotMenu(OBSWeakSource weakFilter, const QPoint &globalPos)
{
	OBSSource filter = OBSGetStrongRef(weakFilter);
	if (!filter)
		return;

	QMenu menu(this);

	QAction *openAct = menu.addAction(tr("Open Plugin Interface"));
	connect(openAct, &QAction::triggered, this, [this, weakFilter]() {
		if (OBSSource f = OBSGetStrongRef(weakFilter); f && !openPluginInterface(f))
			showInFilters(f);
	});

	QAction *filtersAct = menu.addAction(tr("Show in Filters"));
	connect(filtersAct, &QAction::triggered, this, [this, weakFilter]() {
		if (OBSSource f = OBSGetStrongRef(weakFilter))
			showInFilters(f);
	});

	menu.addSeparator();

	QAction *bypassAct = menu.addAction(tr("Bypass"));
	bypassAct->setCheckable(true);
	bypassAct->setChecked(!obs_source_enabled(filter));
	connect(bypassAct, &QAction::triggered, this, [weakFilter]() {
		if (OBSSource f = OBSGetStrongRef(weakFilter))
			toggleBypass(f);
	});

	menu.addSeparator();

	const QString filterUuid = QString::fromUtf8(obs_source_get_uuid(filter));
	auto *midi = ConsoleMidiManager::instance();
	auto addMidi = [&](ConsoleMidiTarget target, const QString &label) {
		if (midi->isLearningTarget(filterUuid, target)) {
			QAction *c = menu.addAction(tr("Cancel MIDI Learn (%1)").arg(label));
			connect(c, &QAction::triggered, midi, &ConsoleMidiManager::cancelLearn);
		} else {
			QAction *l = menu.addAction(tr("MIDI Learn %1…").arg(label));
			connect(l, &QAction::triggered, this,
				[midi, filterUuid, target]() { midi->startLearn(filterUuid, target); });
		}
		if (auto b = midi->bindingFor(filterUuid, target)) {
			QAction *cl = menu.addAction(tr("Clear MIDI %1 (%2)").arg(label, b->displayLabel()));
			connect(cl, &QAction::triggered, this,
				[midi, filterUuid, target]() { midi->clearBinding(filterUuid, target); });
		}
	};

	addMidi(ConsoleMidiTarget::PluginOpen, tr("Open Plugin UI"));
	addMidi(ConsoleMidiTarget::PluginBypass, tr("Bypass"));

	menu.exec(globalPos);
}

bool ConsoleInserts::openPluginInterface(obs_source_t *filter)
{
	OBSProperties props = obs_source_properties(filter);
	if (!props)
		return false;
	for (const char *name : kPluginInterfaceButtons) {
		obs_property_t *btn = obs_properties_get(props, name);
		if (btn && obs_property_get_type(btn) == OBS_PROPERTY_BUTTON && obs_property_visible(btn) &&
		    obs_property_enabled(btn)) {
			obs_property_button_clicked(btn, filter);
			return true;
		}
	}
	return false;
}

void ConsoleInserts::showInFilters(obs_source_t *filter)
{
	Q_UNUSED(filter);
	if (OBSSource src = OBSGetStrongRef(m_weakSource))
		obs_frontend_open_source_filters(src);
}

void ConsoleInserts::toggleBypass(obs_source_t *filter)
{
	obs_source_set_enabled(filter, !obs_source_enabled(filter));
}
