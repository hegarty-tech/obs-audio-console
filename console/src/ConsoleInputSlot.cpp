#include "ConsoleInputSlot.hpp"

#include "ConsoleAudioDevices.hpp"

#include <QMenu>
#include <QMouseEvent>
#include <QPainter>

using ConsoleInputRouting::Channels;
using ConsoleInputRouting::Mode;

namespace {

/* A lone '&' in a menu label is swallowed as a shortcut marker. */
QString menuText(QString text)
{
	return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

QString suffixText(const Channels &channels)
{
	return QString::fromStdString(ConsoleInputRouting::channelSuffix(channels));
}

void addChannelActions(QMenu *menu, const QString &deviceId, const QStringList &inputs, const Channels *current,
		       const ConsoleInputPick &pick)
{
	auto add = [&](QMenu *target, const QString &text, const Channels &channels) {
		QAction *act = target->addAction(text);
		act->setCheckable(true);
		act->setChecked(current && *current == channels);
		QObject::connect(act, &QAction::triggered, menu,
				 [pick, deviceId, channels]() { pick(deviceId, channels); });
	};

	add(menu, ConsoleInputSlot::tr("All channels (OBS mix)"), Channels{});
	menu->addSeparator();
	for (int n = 1; n <= inputs.size(); ++n)
		add(menu, QStringLiteral("%1  ").arg(n) + menuText(inputs[n - 1]), Channels{Mode::Mono, n});
	menu->addSeparator();
	QMenu *pairs = menu->addMenu(ConsoleInputSlot::tr("Stereo pair"));
	for (int n = 1; n + 1 <= inputs.size(); n += 2) {
		const Channels pair{Mode::Pair, n};
		add(pairs, suffixText(pair), pair);
	}
}

} // namespace

void consoleFillInputMenu(QMenu *menu, obs_source_t *source, const ConsoleInputPick &pick)
{
	const ConsoleInputState state = consoleInputState(source);
	if (!state.editable)
		return;

	if (state.missing) {
		QAction *act = menu->addAction(ConsoleInputSlot::tr("%1 (not connected)").arg(menuText(state.name)));
		act->setCheckable(true);
		act->setChecked(true);
		act->setEnabled(false);
	}

	for (const ConsoleInputDevice &device : consoleInputDevices(source)) {
		const bool isCurrent = device.id == state.deviceId;
		const QStringList inputs = state.channelsEditable ? ConsoleAudioDevices::instance()->inputNames(device.id)
								  : QStringList();
		QAction *act = nullptr;
		if (inputs.size() >= 2) {
			QMenu *sub = menu->addMenu(menuText(device.name));
			addChannelActions(sub, device.id, inputs, isCurrent ? &state.channels : nullptr, pick);
			act = sub->menuAction();
		} else {
			act = menu->addAction(menuText(device.name));
			// Re-picking the current device must not reset a map made in Properties.
			const Channels channels = isCurrent ? state.channels : Channels{};
			QObject::connect(act, &QAction::triggered, menu,
					 [pick, id = device.id, channels]() { pick(id, channels); });
		}
		act->setCheckable(true);
		act->setChecked(isCurrent);
	}
}

ConsoleInputSlot::ConsoleInputSlot(QWidget *parent) : QWidget(parent)
{
	setFixedHeight(20);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ConsoleInputSlot::setState(const ConsoleInputState &state)
{
	m_state = state;
	const QString suffix = suffixText(state.channels);
	QString tip = state.name;
	if (!suffix.isEmpty())
		tip += QStringLiteral(" · ") + suffix;
	if (state.missing)
		tip = tr("%1 (not connected)").arg(tip);
	// Device names are arbitrary text, so keep Qt from reading them as HTML.
	setToolTip(QStringLiteral("<span style='white-space:nowrap;'>%1</span>").arg(tip.toHtmlEscaped()));
	setCursor(state.editable ? Qt::PointingHandCursor : Qt::ArrowCursor);
	update();
}

void ConsoleInputSlot::setAccentColor(const QColor &color)
{
	m_accent = color;
	update();
}

void ConsoleInputSlot::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	p.setPen(m_hovered && m_state.editable ? m_accent : QColor("#232831"));
	p.setBrush(QColor("#101216"));
	p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 3.0, 3.0);

	QFont f = font();
	f.setPointSizeF(8.5);
	p.setFont(f);
	const QColor text = !m_state.editable ? QColor("#5e6675")
			    : m_state.missing ? QColor("#f59e0b")
					      : QColor("#c8d0dc");

	QRect area = rect().adjusted(5, 0, -5, 0);
	if (m_state.editable) {
		const QPointF c(area.right() - 2.5, area.center().y() + 0.5);
		p.setPen(QPen(text, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.setBrush(Qt::NoBrush);
		const QPointF chevron[] = {c + QPointF(-2.5, -1.25), c + QPointF(0, 1.25), c + QPointF(2.5, -1.25)};
		p.drawPolyline(chevron, 3);
		area.setRight(area.right() - 8);
	}

	// The channel suffix is laid out first, so only the device name is ever shortened.
	p.setPen(text);
	const QFontMetrics fm(f);
	QString suffix = suffixText(m_state.channels);
	if (!suffix.isEmpty())
		suffix.prepend(QStringLiteral(" · "));
	const int suffixWidth = fm.horizontalAdvance(suffix);
	const QString name = fm.elidedText(m_state.name, Qt::ElideRight, qMax(0, area.width() - suffixWidth));
	p.drawText(area, Qt::AlignVCenter | Qt::AlignLeft, name + suffix);
}

void ConsoleInputSlot::mousePressEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton) {
		QWidget::mousePressEvent(event);
		return;
	}
	event->accept(); // keep the strip from starting a drag
	if (m_state.editable)
		emit menuRequested(mapToGlobal(QPoint(0, height())));
}

void ConsoleInputSlot::enterEvent(QEnterEvent *event)
{
	m_hovered = true;
	update();
	QWidget::enterEvent(event);
}

void ConsoleInputSlot::leaveEvent(QEvent *event)
{
	m_hovered = false;
	update();
	QWidget::leaveEvent(event);
}
