#include "ConsoleChannelStrip.hpp"

#include "ConsoleAudioDevices.hpp"
#include "ConsoleConfig.hpp"
#include "ConsoleInputSlot.hpp"
#include "ConsoleInserts.hpp"
#include "ConsoleLabelStyle.hpp"
#include "ConsoleMidi.hpp"
#include "ConsoleWidgets.hpp"

#include <obs-frontend-api.h>

#include <QApplication>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QInputDialog>
#include <QLabel>
#include <QLinearGradient>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <QVBoxLayout>

ConsoleChannelStrip::ConsoleChannelStrip(obs_source_t *source, const ConsoleOptions &opts,
					 const ConsoleLevel &mainLevel, QWidget *parent)
	: QFrame(parent),
	  m_weakSource(OBSGetWeakRef(source)),
	  m_level(source, mainLevel),
	  m_obsFader(obs_fader_create(OBS_FADER_LOG)),
	  m_uuid(QString::fromUtf8(obs_source_get_uuid(source))),
	  m_sourceName(QString::fromUtf8(obs_source_get_name(source))),
	  m_options(opts)
{
	setFrameShape(QFrame::NoFrame);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	setFixedWidth(static_cast<int>(m_options.density));
	setContextMenuPolicy(Qt::CustomContextMenu);
	connect(this, &QWidget::customContextMenuRequested, this,
		[this](const QPoint &pos) { showStripContextMenu(mapToGlobal(pos)); });

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(1, 1, 1, 1);
	root->setSpacing(0);

	// 0. Input selector
	auto *inputWrap = new QWidget(this);
	auto *inputLay = new QHBoxLayout(inputWrap);
	inputLay->setContentsMargins(4, 4, 4, 0);
	m_inputSlot = new ConsoleInputSlot(inputWrap);
	connect(m_inputSlot, &ConsoleInputSlot::menuRequested, this, &ConsoleChannelStrip::showInputMenu);
	connect(ConsoleAudioDevices::instance(), &ConsoleAudioDevices::devicesChanged, this,
		&ConsoleChannelStrip::refreshInput);
	inputLay->addWidget(m_inputSlot);
	root->addWidget(inputWrap);

	// 1. Inserts section
	auto *insSection = new QWidget(this);
	insSection->setStyleSheet("background: transparent; border-bottom: 1px solid #121418;");
	auto *insLay = new QVBoxLayout(insSection);
	insLay->setContentsMargins(0, 5, 0, 2);
	insLay->setSpacing(2);

	m_insertsHeader = new QLabel(QStringLiteral("INSERTS"), insSection);
	m_insertsHeader->setAlignment(Qt::AlignCenter);
	QFont secFont;
	secFont.setPointSizeF(7.5);
	secFont.setWeight(QFont::Bold);
	consoleStyleLabel(m_insertsHeader, secFont,
			  "color: #5e6675; background: transparent; border: none;");
	insLay->addWidget(m_insertsHeader);

	m_inserts = new ConsoleInserts(source, insSection);
	m_inserts->setAccentColor(consoleAccentColor(m_options.accent));
	insLay->addWidget(m_inserts);
	root->addWidget(insSection);

	// 2. Compact Pan section
	m_panKnob = new ConsolePanKnob(this);
	connect(m_panKnob, &ConsolePanKnob::balanceChanged, this, [this](float bal) {
		m_level.setOwnBalance(bal);
		showLevel();
	});
	root->addWidget(m_panKnob);

	// 3. Fader + Meter Bay
	auto *bay = new QWidget(this);
	bay->setStyleSheet("background: #13151a; border-top: 1px solid #121418; border-bottom: 1px solid #121418;");
	auto *bayLay = new QHBoxLayout(bay);
	bayLay->setContentsMargins(4, 8, 4, 6);
	bayLay->setSpacing(3);

	m_fader = new ConsoleFader(m_obsFader, bay);
	connect(m_fader, &ConsoleFader::deflectionChanged, this, [this](float) {
		m_level.setOwnVolume(obs_fader_get_mul(m_obsFader));
		showLevel();
	});

	m_meter = new ConsoleMeter(source, bay);

	bayLay->addWidget(m_fader);
	bayLay->addWidget(m_meter);
	root->addWidget(bay, 1);

	// 4. Hardware buttons (M / S / MON)
	auto *btnWrap = new QWidget(this);
	auto *btnLay = new QHBoxLayout(btnWrap);
	btnLay->setContentsMargins(5, 6, 5, 4);
	btnLay->setSpacing(3);

	m_muteBtn = new ConsoleButton(QStringLiteral("M"), ConsoleButton::Role::Mute, btnWrap);
	m_soloBtn = new ConsoleButton(QStringLiteral("S"), ConsoleButton::Role::Solo, btnWrap);
	m_monBtn = new ConsoleButton(QStringLiteral("MON"), ConsoleButton::Role::Monitor, btnWrap);

	connect(m_muteBtn, &QAbstractButton::clicked, this, [this](bool checked) {
		if (OBSSource src = OBSGetStrongRef(m_weakSource))
			obs_source_set_muted(src, checked);
	});
	connect(m_soloBtn, &QAbstractButton::clicked, this, [this](bool checked) {
		setSoloChecked(checked);
		emit soloToggled(m_uuid, checked);
	});
	connect(m_monBtn, &QAbstractButton::clicked, this, [this](bool checked) {
		if (OBSSource src = OBSGetStrongRef(m_weakSource)) {
			obs_source_set_monitoring_enabled(src, checked);
		}
	});

	btnLay->addWidget(m_muteBtn);
	btnLay->addWidget(m_soloBtn);
	btnLay->addWidget(m_monBtn);
	root->addWidget(btnWrap);

	// 4b. OBS Audio Track (1-6) SEND button + popup
	m_busAssign = new ConsoleBusAssignBar(this);
	m_busAssign->setSourceName(m_sourceName);
	m_busAssign->setAccentColor(consoleAccentColor(m_options.accent));
	connect(m_busAssign, &ConsoleBusAssignBar::trackToggled, this, [this](int trackIdx, bool enabled) {
		if (m_trackDisabled)
			return;
		if (OBSSource src = OBSGetStrongRef(m_weakSource)) {
			const uint32_t bit = 1u << trackIdx;
			uint32_t m = obs_source_get_audio_mixers(src);
			m = enabled ? (m | bit) : (m & ~bit);
			obs_source_set_audio_mixers(src, m);
			syncFromSource();
			emit mixersChanged();
		}
	});
	root->addWidget(m_busAssign);

	// 5. Tabular dB readout
	auto *dbWrap = new QWidget(this);
	auto *dbLay = new QHBoxLayout(dbWrap);
	dbLay->setContentsMargins(5, 2, 5, 5);
	m_dbLabel = new QLabel(dbWrap);
	m_dbLabel->setAlignment(Qt::AlignCenter);
	QFont dbFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	dbFont.setPointSizeF(8.5);
	consoleStyleLabel(m_dbLabel, dbFont,
			  "color: #c8d0dc; background: #101216; border: 1px solid #232831; border-radius: 3px; padding: 2px 3px;");
	dbLay->addWidget(m_dbLabel);
	root->addWidget(dbWrap);

	// 6. Scribble strip
	m_scribble = new ConsoleScribbleStrip(this);
	m_scribble->setTitle(m_sourceName);
	m_scribble->setSubtitle(QStringLiteral("ACTIVE"));
	QColor scribbleColor = consoleScribbleColor(static_cast<int>(qHash(m_uuid) % 12));
	{
		OBSDataAutoRelease priv = obs_source_get_private_settings(source);
		const char *savedHex = obs_data_get_string(priv, "console_color");
		if (savedHex && *savedHex) {
			QColor parsed(QString::fromUtf8(savedHex));
			if (parsed.isValid())
				scribbleColor = parsed;
		}
	}
	m_activeScribbleColor = scribbleColor;
	m_scribble->setColor(scribbleColor);
	connect(m_scribble, &ConsoleScribbleStrip::colorChanged, this, [this](const QColor &c) {
		m_activeScribbleColor = c;
		if (OBSSource src = OBSGetStrongRef(m_weakSource)) {
			OBSDataAutoRelease priv = obs_source_get_private_settings(src);
			obs_data_set_string(priv, "console_color", c.name().toUtf8().constData());
		}
	});
	connect(m_scribble, &ConsoleScribbleStrip::contextMenuRequested, this, &ConsoleChannelStrip::showStripContextMenu);
	connect(m_scribble, &ConsoleScribbleStrip::dragOrderMoved, this, [this](const QPoint &gp) {
		setDraggingHighlight(true);
		emit dragMoved(m_uuid, gp);
	});
	connect(m_scribble, &ConsoleScribbleStrip::dragOrderFinished, this, [this]() {
		setDraggingHighlight(false);
		emit dragFinished();
	});
	m_scribble->installEventFilter(this);
	root->addWidget(m_scribble);

	// OBS signals
	signal_handler_t *sh = obs_source_get_signal_handler(source);
	m_signals.emplace_back(sh, "volume", obsVolumeChanged, this);
	m_signals.emplace_back(sh, "audio_balance", obsBalanceChanged, this);
	m_signals.emplace_back(sh, "mute", obsMutedChanged, this);
	m_signals.emplace_back(sh, "monitor", obsMonitoringChanged, this);
	m_signals.emplace_back(sh, "audio_mixers", obsMixersChanged, this);
	m_signals.emplace_back(sh, "update", obsUpdated, this);
	m_signals.emplace_back(sh, "rename", obsRenamed, this);
	m_signals.emplace_back(sh, "destroy", obsDestroyed, this);
	m_signals.emplace_back(sh, "remove", obsDestroyed, this);

	// Right-click MIDI Learn on Fader, Pan, M, S, MON
	auto attachMidi = [this](QWidget *w, ConsoleMidiTarget target) {
		w->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(w, &QWidget::customContextMenuRequested, this, [this, w, target](const QPoint &pos) {
			auto *midi = ConsoleMidiManager::instance();
			QMenu menu(w);
			if (midi->isLearningTarget(m_uuid, target)) {
				QAction *c = menu.addAction(tr("Cancel MIDI Learn"));
				connect(c, &QAction::triggered, midi, &ConsoleMidiManager::cancelLearn);
			} else {
				QAction *l = menu.addAction(
					tr("MIDI Learn %1…").arg(ConsoleMidiManager::targetName(target)));
				connect(l, &QAction::triggered, this,
					[midi, id = m_uuid, target]() { midi->startLearn(id, target); });
			}
			if (auto b = midi->bindingFor(m_uuid, target)) {
				QAction *cl = menu.addAction(tr("Clear MIDI (%1)").arg(b->displayLabel()));
				connect(cl, &QAction::triggered, this,
					[midi, id = m_uuid, target]() { midi->clearBinding(id, target); });
			}
			menu.exec(w->mapToGlobal(pos));
		});
	};
	attachMidi(m_fader, ConsoleMidiTarget::Fader);
	attachMidi(m_panKnob, ConsoleMidiTarget::Pan);
	attachMidi(m_muteBtn, ConsoleMidiTarget::Mute);
	attachMidi(m_soloBtn, ConsoleMidiTarget::Solo);
	attachMidi(m_monBtn, ConsoleMidiTarget::Monitor);

	auto *midi = ConsoleMidiManager::instance();
	connect(midi, &ConsoleMidiManager::learnStateChanged, this, [this, midi](bool, QString, ConsoleMidiTarget) {
		m_fader->setMidiLearning(midi->isLearningTarget(m_uuid, ConsoleMidiTarget::Fader));
		m_panKnob->setMidiLearning(midi->isLearningTarget(m_uuid, ConsoleMidiTarget::Pan));
		m_muteBtn->setMidiLearning(midi->isLearningTarget(m_uuid, ConsoleMidiTarget::Mute));
		m_soloBtn->setMidiLearning(midi->isLearningTarget(m_uuid, ConsoleMidiTarget::Solo));
		m_monBtn->setMidiLearning(midi->isLearningTarget(m_uuid, ConsoleMidiTarget::Monitor));
	});
	connect(midi, &ConsoleMidiManager::controlMappedValue, this,
		[this](QString srcId, ConsoleMidiTarget target, float norm, bool) {
			if (srcId != m_uuid || m_trackDisabled)
				return;
			OBSSource src = OBSGetStrongRef(m_weakSource);
			if (!src)
				return;
			switch (target) {
			case ConsoleMidiTarget::Fader:
				obs_fader_set_deflection(m_obsFader, norm);
				m_level.setOwnVolume(obs_fader_get_mul(m_obsFader));
				showLevel();
				break;
			case ConsoleMidiTarget::Pan:
				m_level.setOwnBalance(norm);
				showLevel();
				break;
			case ConsoleMidiTarget::Mute:
				obs_source_set_muted(src, !obs_source_muted(src));
				break;
			case ConsoleMidiTarget::Solo:
				m_soloed = !m_soloed;
				setSoloChecked(m_soloed);
				emit soloToggled(m_uuid, m_soloed);
				break;
			case ConsoleMidiTarget::Monitor: {
				bool nowOn = !obs_source_get_monitoring_enabled(src);
				obs_source_set_monitoring_enabled(src, nowOn);
				syncFromSource();
				break;
			}
			default:
				break;
			}
		});

	applyOptions(m_options);
	syncFromSource();
	refreshInput();
}

ConsoleChannelStrip::~ConsoleChannelStrip()
{
	m_signals.clear();
}

void ConsoleChannelStrip::obsVolumeChanged(void *data, calldata_t *params)
{
	if (ConsoleTrackLevel::isApplying())
		return;
	auto *self = static_cast<ConsoleChannelStrip *>(data);
	const float volume = static_cast<float>(calldata_float(params, "volume"));
	QMetaObject::invokeMethod(
		self,
		[self, volume]() {
			self->m_level.volumeChangedElsewhere(volume);
			self->showLevel();
		},
		Qt::QueuedConnection);
}

void ConsoleChannelStrip::obsBalanceChanged(void *data, calldata_t *params)
{
	if (ConsoleTrackLevel::isApplying())
		return;
	auto *self = static_cast<ConsoleChannelStrip *>(data);
	const float balance = static_cast<float>(calldata_float(params, "balance"));
	QMetaObject::invokeMethod(
		self,
		[self, balance]() {
			self->m_level.balanceChangedElsewhere(balance);
			self->showLevel();
		},
		Qt::QueuedConnection);
}

void ConsoleChannelStrip::setMainLevel(const ConsoleLevel &mainLevel)
{
	m_level.setMain(mainLevel);
	m_meter->setTrackLevel(m_level.own(), m_level.applied());
}

void ConsoleChannelStrip::showLevel()
{
	obs_fader_set_mul(m_obsFader, m_level.own().volume);
	m_fader->setDeflection(obs_fader_get_deflection(m_obsFader));
	m_panKnob->setBalance(m_level.own().balance);
	m_meter->setTrackLevel(m_level.own(), m_level.applied());
	updateDbText();
}

void ConsoleChannelStrip::obsMutedChanged(void *data, calldata_t *)
{
	auto *self = static_cast<ConsoleChannelStrip *>(data);
	QMetaObject::invokeMethod(self, [self]() { self->syncFromSource(); }, Qt::QueuedConnection);
}

void ConsoleChannelStrip::obsMonitoringChanged(void *data, calldata_t *)
{
	auto *self = static_cast<ConsoleChannelStrip *>(data);
	QMetaObject::invokeMethod(self, [self]() { self->syncFromSource(); }, Qt::QueuedConnection);
}

void ConsoleChannelStrip::obsMixersChanged(void *data, calldata_t *)
{
	auto *self = static_cast<ConsoleChannelStrip *>(data);
	QMetaObject::invokeMethod(
		self,
		[self]() {
			self->syncFromSource();
			emit self->mixersChanged();
		},
		Qt::QueuedConnection);
}

void ConsoleChannelStrip::obsUpdated(void *data, calldata_t *)
{
	auto *self = static_cast<ConsoleChannelStrip *>(data);
	QMetaObject::invokeMethod(self, [self]() { self->refreshInput(); }, Qt::QueuedConnection);
}

void ConsoleChannelStrip::obsRenamed(void *data, calldata_t *params)
{
	auto *self = static_cast<ConsoleChannelStrip *>(data);
	QString newName = QString::fromUtf8(calldata_string(params, "new_name"));
	QMetaObject::invokeMethod(
		self,
		[self, newName]() {
			self->m_sourceName = newName;
			self->m_scribble->setTitle(newName);
			if (self->m_busAssign)
				self->m_busAssign->setSourceName(newName);
		},
		Qt::QueuedConnection);
}

void ConsoleChannelStrip::obsDestroyed(void *data, calldata_t *)
{
	auto *self = static_cast<ConsoleChannelStrip *>(data);
	QString id = self->m_uuid;
	QMetaObject::invokeMethod(self, [self, id]() { emit self->sourceDestroyed(id); }, Qt::QueuedConnection);
}

void ConsoleChannelStrip::syncFromSource()
{
	OBSSource src = OBSGetStrongRef(m_weakSource);
	if (!src)
		return;
	const uint32_t mixers = obs_source_get_audio_mixers(src) & ((1u << MAX_AUDIO_MIXES) - 1u);
	m_trackDisabled = (mixers == 0);

	m_muted = obs_source_muted(src);
	m_monitoring = obs_source_get_monitoring_enabled(src);
	m_muteBtn->setChecked(m_muted);
	m_monBtn->setChecked(m_monitoring);
	auto *midi = ConsoleMidiManager::instance();
	midi->setControlState(m_uuid, ConsoleMidiTarget::Mute, m_muted);
	midi->setControlState(m_uuid, ConsoleMidiTarget::Solo, m_soloed);
	midi->setControlState(m_uuid, ConsoleMidiTarget::Monitor, m_monitoring);
	m_meter->setMuted(m_trackDisabled || (m_muted && !m_monitoring));
	m_panKnob->setReadOnly(m_trackDisabled);
	m_fader->setLocked(m_trackDisabled);
	m_muteBtn->setEnabled(!m_trackDisabled);
	m_soloBtn->setEnabled(!m_trackDisabled);
	m_monBtn->setEnabled(!m_trackDisabled);
	m_inserts->setEnabled(!m_trackDisabled);
	if (m_busAssign) {
		m_busAssign->setMixers(mixers);
		m_busAssign->setEnabled(!m_trackDisabled);
	}

	m_scribble->setSubtitle(m_trackDisabled ? QStringLiteral("DISABLED") : m_categoryText);
	m_scribble->setColor(m_trackDisabled ? QColor("#4b5362") : m_activeScribbleColor);
	m_scribble->setColorClickable(!m_trackDisabled);

	if (!m_dragPlaceholder) {
		if (m_trackDisabled) {
			auto *eff = new QGraphicsOpacityEffect(this);
			eff->setOpacity(0.42);
			setGraphicsEffect(eff);
		} else {
			setGraphicsEffect(nullptr);
		}
	}

	showLevel();
	update();
}

void ConsoleChannelStrip::setTrackDisabled(bool disabled)
{
	OBSSource src = OBSGetStrongRef(m_weakSource);
	if (!src)
		return;

	constexpr uint32_t kAllMixes = (1u << MAX_AUDIO_MIXES) - 1u;
	OBSDataAutoRelease priv = obs_source_get_private_settings(src);

	if (disabled) {
		uint32_t cur = obs_source_get_audio_mixers(src) & kAllMixes;
		if (cur != 0) {
			obs_data_set_int(priv, "console_prev_mixers", static_cast<long long>(cur));
		}
		obs_source_set_audio_mixers(src, 0);
	} else {
		uint32_t prev = static_cast<uint32_t>(obs_data_get_int(priv, "console_prev_mixers")) & kAllMixes;
		if (prev == 0)
			prev = kAllMixes;
		obs_source_set_audio_mixers(src, prev);
	}
	syncFromSource();
}

bool ConsoleChannelStrip::isTrackHidden() const
{
	OBSSource src = OBSGetStrongRef(m_weakSource);
	if (!src)
		return false;
	OBSDataAutoRelease priv = obs_source_get_private_settings(src);
	return obs_data_get_bool(priv, "mixer_hidden");
}

void ConsoleChannelStrip::updateDbText()
{
	const float db = obs_mul_to_db(m_level.own().volume);
	m_dbLabel->setText(db < -96.0f ? QStringLiteral("-∞ dB") : QString::number(db, 'f', 1).append(" dB"));
}

void ConsoleChannelStrip::applyOptions(const ConsoleOptions &opts)
{
	m_options = opts;
	const bool compact = (opts.density == ConsoleDensity::Compact);
	setFixedWidth(static_cast<int>(opts.density));
	const QColor acc = consoleAccentColor(opts.accent);
	m_inserts->setAccentColor(acc);
	m_inputSlot->setAccentColor(acc);
	m_panKnob->setAccentColor(acc);
	m_fader->setCompact(compact);
	m_meter->setMeterStyle(opts.meterStyle);
	m_monBtn->setAccentColor(acc);
	if (m_busAssign)
		m_busAssign->setAccentColor(acc);
	update();
}

void ConsoleChannelStrip::refreshBusAppearance()
{
	if (m_busAssign)
		m_busAssign->update();
}

void ConsoleChannelStrip::setHeightMode(bool collapsedInserts, bool ultraShort)
{
	m_inputSlot->parentWidget()->setVisible(!ultraShort);
	m_insertsHeader->setVisible(!collapsedInserts);
	m_inserts->setCollapsedMode(collapsedInserts);
	if (m_busAssign)
		m_busAssign->setVisible(!ultraShort);
	m_scribble->setUltraShort(ultraShort);
}

void ConsoleChannelStrip::setCategoryText(const QString &category)
{
	m_categoryText = category;
	m_scribble->setSubtitle(m_trackDisabled ? QStringLiteral("DISABLED") : m_categoryText);
}

void ConsoleChannelStrip::setSoloChecked(bool solo)
{
	m_soloed = solo;
	QSignalBlocker b(m_soloBtn);
	m_soloBtn->setChecked(solo);
	ConsoleMidiManager::instance()->setControlState(m_uuid, ConsoleMidiTarget::Solo, solo);
}

void ConsoleChannelStrip::setDraggingHighlight(bool dragging)
{
	m_draggingHighlight = dragging;
	update();
}

void ConsoleChannelStrip::setDragPlaceholder(bool placeholder)
{
	m_dragPlaceholder = placeholder;
	if (placeholder) {
		auto *eff = new QGraphicsOpacityEffect(this);
		eff->setOpacity(0.22);
		setGraphicsEffect(eff);
	} else if (m_trackDisabled) {
		auto *eff = new QGraphicsOpacityEffect(this);
		eff->setOpacity(0.42);
		setGraphicsEffect(eff);
	} else {
		setGraphicsEffect(nullptr);
	}
	update();
}

/* Kept out of syncFromSource(): listing devices is too slow to run on every fader or mute change. */
void ConsoleChannelStrip::refreshInput()
{
	if (OBSSource src = OBSGetStrongRef(m_weakSource))
		m_inputSlot->setState(consoleInputState(src));
}

void ConsoleChannelStrip::showInputMenu(const QPoint &globalPos)
{
	OBSSource src = OBSGetStrongRef(m_weakSource);
	if (!src)
		return;
	auto *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	consoleFillInputMenu(menu, src, [this](const QString &id, ConsoleInputRouting::Channels c) { pickInput(id, c); });
	menu->popup(globalPos);
}

void ConsoleChannelStrip::pickInput(const QString &deviceId, ConsoleInputRouting::Channels channels)
{
	OBSSource src = OBSGetStrongRef(m_weakSource);
	if (!src)
		return;
	const ConsoleInputState current = consoleInputState(src);
	if (current.deviceId == deviceId && (!current.channelsEditable || current.channels == channels))
		return;

	if (!obs_frontend_streaming_active() && !obs_frontend_recording_active()) {
		applyInput(deviceId, channels);
		return;
	}

	// Not modal-blocking: the source, and this strip, may be deleted while the question is open.
	auto *box = new QMessageBox(QMessageBox::Question, tr("Change Input While Live?"),
				    tr("Changing the input of \"%1\" will briefly interrupt its audio in your stream or recording.")
					    .arg(m_sourceName),
				    QMessageBox::Yes | QMessageBox::No, window());
	box->setAttribute(Qt::WA_DeleteOnClose);
	box->setTextFormat(Qt::PlainText);
	box->setDefaultButton(QMessageBox::No);
	connect(box, &QMessageBox::finished, this, [this, deviceId, channels](int result) {
		if (result == QMessageBox::Yes)
			applyInput(deviceId, channels);
	});
	box->open();
}

void ConsoleChannelStrip::applyInput(const QString &deviceId, ConsoleInputRouting::Channels channels)
{
	if (OBSSource src = OBSGetStrongRef(m_weakSource))
		consoleApplyInput(src, deviceId, channels);
}

void ConsoleChannelStrip::showStripContextMenu(const QPoint &globalPos)
{
	OBSSource src = OBSGetStrongRef(m_weakSource);
	if (!src)
		return;

	auto *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	QAction *renameAct = menu->addAction(tr("Rename…"));
	connect(renameAct, &QAction::triggered, this, [this]() {
		OBSSource s = OBSGetStrongRef(m_weakSource);
		if (!s)
			return;
		bool ok = false;
		QString newName = QInputDialog::getText(window(), tr("Rename Source"), tr("Please enter the new name:"),
							QLineEdit::Normal, m_sourceName, &ok)
					  .trimmed();
		if (!ok || newName.isEmpty() || newName == m_sourceName)
			return;
		OBSSourceAutoRelease existing = obs_get_source_by_name(newName.toUtf8().constData());
		if (existing && existing != s) {
			QMessageBox::warning(window(), tr("Name Already Exists"),
					     tr("A source named \"%1\" already exists.").arg(newName));
			return;
		}
		obs_source_set_name(s, newName.toUtf8().constData());
	});

	QAction *colorAct = menu->addAction(tr("Track Color…"));
	connect(colorAct, &QAction::triggered, this, [this]() { m_scribble->showColorPicker(); });

	if (consoleInputState(src).editable) {
		consoleFillInputMenu(menu->addMenu(tr("Input")), src,
				     [this](const QString &id, ConsoleInputRouting::Channels c) { pickInput(id, c); });
	}

	QAction *disableAct = menu->addAction(m_trackDisabled ? tr("Enable Track (Route to Main)")
							      : tr("Disable Track (Unroute from Main)"));
	connect(disableAct, &QAction::triggered, this, [this]() { setTrackDisabled(!m_trackDisabled); });

	const bool hidden = isTrackHidden();
	QAction *hideAct = menu->addAction(hidden ? tr("Unhide Track") : tr("Hide Track"));
	connect(hideAct, &QAction::triggered, this, [this, hidden]() { emit hideRequested(m_uuid, !hidden); });

	QAction *unhideAllAct = menu->addAction(tr("Unhide All Tracks"));
	connect(unhideAllAct, &QAction::triggered, this, &ConsoleChannelStrip::unhideAllRequested);

	menu->addSeparator();
	QAction *leftAct = menu->addAction(tr("Move Track Left"));
	connect(leftAct, &QAction::triggered, this, [this]() { emit moveRequested(m_uuid, -1); });
	QAction *rightAct = menu->addAction(tr("Move Track Right"));
	connect(rightAct, &QAction::triggered, this, [this]() { emit moveRequested(m_uuid, 1); });
	QAction *resetAct = menu->addAction(tr("Reset Track Order"));
	connect(resetAct, &QAction::triggered, this, &ConsoleChannelStrip::resetOrderRequested);

	menu->addSeparator();
	QAction *filtersAct = menu->addAction(tr("Filters"));
	connect(filtersAct, &QAction::triggered, this, [this]() {
		if (OBSSource s = OBSGetStrongRef(m_weakSource))
			obs_frontend_open_source_filters(s);
	});
	QAction *propsAct = menu->addAction(tr("Properties"));
	connect(propsAct, &QAction::triggered, this, [this]() {
		if (OBSSource s = OBSGetStrongRef(m_weakSource))
			obs_frontend_open_source_properties(s);
	});

	menu->popup(globalPos);
}

QString ConsoleChannelStrip::buildSourceTooltipHtml() const
{
	OBSSource src = OBSGetStrongRef(m_weakSource);
	if (!src)
		return {};

	const char *idStr = obs_source_get_id(src);
	const char *dispType = idStr ? obs_source_get_display_name(idStr) : nullptr;
	const QString typeName = (dispType && *dispType) ? QString::fromUtf8(dispType)
							 : QString::fromUtf8(idStr ? idStr : "Audio Source");

	QString scopeText = m_categoryText;
	if (m_categoryText == QStringLiteral("GLOBAL"))
		scopeText = QStringLiteral("Global Audio Device");
	else if (m_categoryText == QStringLiteral("SCENE") || m_categoryText == QStringLiteral("ACTIVE"))
		scopeText = QStringLiteral("Current Scene Source");
	else if (m_categoryText == QStringLiteral("INACTIVE"))
		scopeText = QStringLiteral("Inactive Source");

	// Friendly input device / media file / URL lookup
	QString inputDetail;
	{
		OBSDataAutoRelease settings = obs_source_get_settings(src);
		const char *devId = obs_data_get_string(settings, "device");
		const ConsoleInputState input = consoleInputState(src);
		if (input.editable) {
			const std::string suffix = ConsoleInputRouting::channelSuffix(input.channels);
			inputDetail = input.name;
			if (!suffix.empty())
				inputDetail += QStringLiteral(" · ") + QString::fromStdString(suffix);
			if (input.missing)
				inputDetail += QStringLiteral(" (not connected)");
		} else if (devId && *devId) {
			OBSProperties props = obs_source_properties(src);
			obs_property_t *p = props ? obs_properties_get(props, "device") : nullptr;
			if (p && obs_property_get_type(p) == OBS_PROPERTY_LIST) {
				const size_t n = obs_property_list_item_count(p);
				for (size_t i = 0; i < n; ++i) {
					const char *val = obs_property_list_item_string(p, i);
					if (val && strcmp(val, devId) == 0) {
						inputDetail = QString::fromUtf8(obs_property_list_item_name(p, i));
						break;
					}
				}
			}
			if (inputDetail.isEmpty())
				inputDetail = QString::fromUtf8(devId);
		} else {
			const char *file = obs_data_get_string(settings, "local_file");
			const char *url = obs_data_get_string(settings, "url");
			if (file && *file)
				inputDetail = QFileInfo(QString::fromUtf8(file)).fileName();
			else if (url && *url)
				inputDetail = QString::fromUtf8(url);
		}
	}

	const bool forceMono = (obs_source_get_flags(src) & OBS_SOURCE_FLAG_FORCE_MONO) != 0;
	const long long syncMs = obs_source_get_sync_offset(src) / 1000000LL;
	const QString syncStr = (syncMs > 0) ? QStringLiteral("+%1 ms").arg(syncMs) : QStringLiteral("%1 ms").arg(syncMs);

	const QString monStr = m_monitoring ? (m_trackDisabled ? QStringLiteral("Monitor Only")
							       : QStringLiteral("Monitor &amp; Output"))
					    : QStringLiteral("Off");

	// Active Sends (Tracks 1-6) with color swatches
	const uint32_t mixers = obs_source_get_audio_mixers(src) & ((1u << MAX_AUDIO_MIXES) - 1u);
	QStringList sendBadges;
	for (int i = 0; i < MAX_AUDIO_MIXES; ++i) {
		if (mixers & (1u << i)) {
			const QColor c = (i == 0) ? consoleScribbleColor(5) : ConsoleConfig::instance().busTrackColor(i);
			const QString n = ConsoleConfig::instance().busTrackName(i);
			sendBadges << QStringLiteral("<span style='color:%1;'>&#9632;</span> %2 %3")
					      .arg(c.name())
					      .arg(i + 1)
					      .arg(n.toHtmlEscaped());
		}
	}
	const QString sendsHtml = sendBadges.isEmpty()
					  ? QStringLiteral("<span style='color:#ef4444;'>Disabled (no tracks)</span>")
					  : sendBadges.join(QStringLiteral(" &middot; "));

	// Filters / Inserts
	struct FilterCtx {
		int active = 0;
		int bypassed = 0;
		QStringList names;
	} fctx;
	obs_source_enum_filters(
		src,
		[](obs_source_t *, obs_source_t *filter, void *param) {
			if (!filter)
				return;
			auto *c = static_cast<FilterCtx *>(param);
			const bool en = obs_source_enabled(filter);
			if (en)
				++c->active;
			else
				++c->bypassed;
			const char *fn = obs_source_get_name(filter);
			if (fn && *fn) {
				QString s = QString::fromUtf8(fn).toHtmlEscaped();
				if (!en)
					s = QStringLiteral("<span style='color:#7b8494;'>%1 (off)</span>").arg(s);
				c->names << s;
			}
		},
		&fctx);

	QString filtersHtml;
	if (fctx.names.isEmpty()) {
		filtersHtml = QStringLiteral("<span style='color:#8c95a6;'>None</span>");
	} else {
		QStringList shown = fctx.names.mid(0, 6);
		if (fctx.names.size() > 6)
			shown << QStringLiteral("+%1 more").arg(fctx.names.size() - 6);
		filtersHtml = shown.join(QStringLiteral(", "));
	}

	// MIDI bindings on this channel strip
	QStringList midiList;
	auto *midi = ConsoleMidiManager::instance();
	const ConsoleMidiTarget targets[] = {ConsoleMidiTarget::Fader, ConsoleMidiTarget::Pan, ConsoleMidiTarget::Mute,
					     ConsoleMidiTarget::Solo, ConsoleMidiTarget::Monitor};
	for (ConsoleMidiTarget t : targets) {
		if (auto b = midi->bindingFor(m_uuid, t)) {
			midiList << QStringLiteral("%1 (%2)")
					    .arg(ConsoleMidiManager::targetName(t).toHtmlEscaped())
					    .arg(b->displayLabel().toHtmlEscaped());
		}
	}

	const QColor stripCol = m_trackDisabled ? QColor("#64748b") : m_activeScribbleColor;

	QString html;
	html += QStringLiteral("<div style='min-width:230px;'>");
	html += QStringLiteral("<div style='font-size:12px; margin-bottom:2px;'>"
			       "<span style='color:%1;'>&#9632;</span> <b>%2</b></div>")
			.arg(stripCol.name())
			.arg(m_sourceName.toHtmlEscaped());
	html += QStringLiteral("<div style='color:#8c95a6; margin-bottom:5px;'>%1 &middot; %2</div>")
			.arg(typeName.toHtmlEscaped())
			.arg(scopeText.toHtmlEscaped());
	if (!inputDetail.isEmpty()) {
		html += QStringLiteral("<div style='margin-bottom:3px;'><b>Input:</b> %1</div>")
				.arg(inputDetail.toHtmlEscaped());
	}
	html += QStringLiteral("<div style='margin-bottom:3px;'><b>Audio:</b> %1 &middot; Sync %2 &middot; Mon: %3</div>")
			.arg(forceMono ? QStringLiteral("Force Mono") : QStringLiteral("Stereo"))
			.arg(syncStr)
			.arg(monStr);
	html += QStringLiteral("<div style='margin-bottom:3px;'><b>Sends:</b> %1</div>").arg(sendsHtml);
	html += QStringLiteral("<div style='margin-bottom:2px;'><b>Inserts (%1):</b> %2</div>")
			.arg(fctx.active)
			.arg(filtersHtml);
	if (!midiList.isEmpty()) {
		html += QStringLiteral("<div style='margin-top:3px;'><b>MIDI:</b> %1</div>")
				.arg(midiList.join(QStringLiteral(", ")));
	}
	html += QStringLiteral("</div>");
	return html;
}

bool ConsoleChannelStrip::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_scribble && event->type() == QEvent::ToolTip) {
		auto *he = static_cast<QHelpEvent *>(event);
		QToolTip::showText(he->globalPos(), buildSourceTooltipHtml(), m_scribble);
		return true;
	}
	return QFrame::eventFilter(watched, event);
}

void ConsoleChannelStrip::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const QColor acc = consoleAccentColor(m_options.accent);
	QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

	if (m_dragPlaceholder) {
		p.setPen(QPen(acc, 1.5, Qt::DashLine));
		p.setBrush(QColor(17, 20, 26, 200));
		p.drawRoundedRect(r.adjusted(1.0, 1.0, -1.0, -1.0), 5.0, 5.0);
		return;
	}

	QLinearGradient bg(r.topLeft(), r.bottomLeft());
	bg.setColorAt(0.0, m_draggingHighlight ? QColor("#2a303b") : QColor("#21252c"));
	bg.setColorAt(0.45, m_draggingHighlight ? QColor("#222731") : QColor("#1b1e24"));
	bg.setColorAt(1.0, QColor("#171a1f"));

	p.setPen(m_draggingHighlight ? QPen(acc, 1.8) : QPen(QColor("#2b303a"), 1.0));
	p.setBrush(bg);
	p.drawRoundedRect(r, 5.0, 5.0);
}

void ConsoleChannelStrip::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		m_pressActive = true;
		m_dragStarted = false;
		m_pressPos = event->globalPosition().toPoint();
		event->accept();
		return;
	}
	QFrame::mousePressEvent(event);
}

void ConsoleChannelStrip::mouseMoveEvent(QMouseEvent *event)
{
	if (m_pressActive && (event->buttons() & Qt::LeftButton)) {
		QPoint gp = event->globalPosition().toPoint();
		if (!m_dragStarted && (gp - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
			m_dragStarted = true;
			setCursor(Qt::ClosedHandCursor);
			setDraggingHighlight(true);
		}
		if (m_dragStarted) {
			emit dragMoved(m_uuid, gp);
			event->accept();
			return;
		}
	}
	QFrame::mouseMoveEvent(event);
}

void ConsoleChannelStrip::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_pressActive && event->button() == Qt::LeftButton) {
		m_pressActive = false;
		if (m_dragStarted) {
			m_dragStarted = false;
			unsetCursor();
			setDraggingHighlight(false);
			emit dragFinished();
		}
		event->accept();
		return;
	}
	QFrame::mouseReleaseEvent(event);
}
