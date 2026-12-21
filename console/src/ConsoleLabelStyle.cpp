#include "ConsoleLabelStyle.hpp"

#include <QFontDatabase>

void consoleStyleLabel(QLabel *label, const QFont &font, const QString &css)
{
	QString rules = QStringLiteral("font-size: %1pt; font-weight: %2; ").arg(font.pointSizeF()).arg(font.weight());
	// Readouts need their digits to line up; other labels follow the theme's typeface.
	if (font.family() == QFontDatabase::systemFont(QFontDatabase::FixedFont).family())
		rules += QStringLiteral("font-family: \"%1\"; ").arg(font.family());
	label->setFont(font);
	label->setStyleSheet(rules + css);
}
