#pragma once

#include "ConsoleInputSource.hpp"

#include <QColor>
#include <QWidget>

#include <functional>

class QMenu;

using ConsoleInputPick = std::function<void(const QString &deviceId, ConsoleInputRouting::Channels channels)>;

/* Adds the source's devices and their inputs to a menu. Shared by the slot and the strip's right-click menu. */
void consoleFillInputMenu(QMenu *menu, obs_source_t *source, const ConsoleInputPick &pick);

/* Input readout at the top of a channel strip; click to choose another input. */
class ConsoleInputSlot : public QWidget {
	Q_OBJECT

public:
	explicit ConsoleInputSlot(QWidget *parent = nullptr);

	void setState(const ConsoleInputState &state);
	void setAccentColor(const QColor &color);

	QSize sizeHint() const override { return QSize(70, 20); }
	QSize minimumSizeHint() const override { return QSize(40, 20); }

signals:
	void menuRequested(const QPoint &globalPos); // bottom-left of the slot

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	ConsoleInputState m_state;
	QColor m_accent = QColor("#38bdf8");
	bool m_hovered = false;
};
