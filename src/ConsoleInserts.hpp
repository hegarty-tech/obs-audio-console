#pragma once

#include <obs.hpp>

#include <QAbstractButton>
#include <QColor>
#include <QWidget>

#include <set>
#include <vector>

class QVBoxLayout;

class ConsoleInsertButton : public QAbstractButton {
	Q_OBJECT

public:
	enum class SlotKind { Filled, Empty, Placeholder };

	explicit ConsoleInsertButton(const QString &text, QWidget *parent = nullptr);

	void setStyleState(const QColor &accent, SlotKind kind, bool bypassed = false);
	void setMidiLearning(bool learning)
	{
		m_midiLearning = learning;
		update();
	}

	QSize sizeHint() const override { return QSize(0, 19); }
	QSize minimumSizeHint() const override { return QSize(0, 19); }

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	QColor m_accent = QColor("#38bdf8");
	SlotKind m_kind = SlotKind::Filled;
	bool m_bypassed = false;
	bool m_midiLearning = false;
};

/* Standalone DAW-style inserts rack + collapsed [• FX n/m ▾] popup + MIDI Learn. */
class ConsoleInserts : public QWidget {
	Q_OBJECT

public:
	explicit ConsoleInserts(obs_source_t *source, QWidget *parent = nullptr);
	~ConsoleInserts() override;

	void setAccentColor(const QColor &accent);
	void setCollapsedMode(bool collapsed);

private:
	static void obsFiltersChanged(void *data, calldata_t *params);
	static std::set<ConsoleInserts *> &instances();
	static void syncHeights();

	void setPlaceholderCount(int count);
	void scheduleRefresh();
	void refresh();
	void slotClicked(OBSWeakSource weakFilter);
	void showSlotMenu(OBSWeakSource weakFilter, const QPoint &globalPos);
	void showCollapsedPopup(QWidget *anchor);

	static bool openPluginInterface(obs_source_t *filter);
	void showInFilters(obs_source_t *filter);
	static void toggleBypass(obs_source_t *filter);

	OBSWeakSource m_weakSource;
	QVBoxLayout *m_slotLayout = nullptr;
	std::vector<OBSSignal> m_sourceSignals;
	std::vector<OBSSignal> m_filterSignals;
	std::vector<QWidget *> m_placeholders;
	int m_filterCount = 0;
	bool m_refreshPending = false;
	bool m_collapsed = false;
	QColor m_accent = QColor("#38bdf8");
};
