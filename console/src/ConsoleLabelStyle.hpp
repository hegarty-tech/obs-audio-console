#pragma once

#include <QFont>
#include <QLabel>
#include <QString>

/* Themes set a font size on every QWidget, and a stylesheet beats setFont(). */
void consoleStyleLabel(QLabel *label, const QFont &font, const QString &css);
