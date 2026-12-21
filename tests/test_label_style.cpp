#include "ConsoleLabelStyle.hpp"
#include "check.hpp"

#include <QApplication>
#include <QFontDatabase>

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	app.setStyleSheet("QWidget { font-size: 12pt; font-family: Helvetica; }"); // as OBS's Yami theme does

	QFont small;
	small.setPointSizeF(7.5);
	small.setWeight(QFont::Bold);
	QLabel label("INSERTS");
	consoleStyleLabel(&label, small, "color: #5e6675;");
	label.ensurePolished();
	CHECK(label.font().pointSizeF() == 7.5);
	CHECK(label.font().weight() == QFont::Bold);

	QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	mono.setPointSizeF(8.5);
	QLabel readout("-12.0 dB");
	consoleStyleLabel(&readout, mono, "color: #c8d0dc; padding: 2px 3px;");
	readout.ensurePolished();
	CHECK(readout.font().pointSizeF() == 8.5);
	CHECK(readout.font().family() == mono.family());
	return g_failures ? 1 : 0;
}
