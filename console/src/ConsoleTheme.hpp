#pragma once

#include <QColor>
#include <array>

enum class ConsoleDensity {
	Standard = 92,
	Compact = 78,
};

enum class ConsoleMeterStyle {
	SegmentedLED = 0,
	Smooth = 1,
};

enum class ConsoleAccent {
	Blue = 0,
	Amber = 1,
	Emerald = 2,
};

struct ConsoleOptions {
	ConsoleDensity density = ConsoleDensity::Standard;
	ConsoleMeterStyle meterStyle = ConsoleMeterStyle::SegmentedLED;
	ConsoleAccent accent = ConsoleAccent::Blue;
	uint32_t visibleBusTracks = 0; // Bitmask for OBS Tracks 2-6 (bits 1..5)
};

inline QColor consoleAccentColor(ConsoleAccent accent)
{
	switch (accent) {
	case ConsoleAccent::Amber:
		return QColor("#f59e0b");
	case ConsoleAccent::Emerald:
		return QColor("#34d399");
	case ConsoleAccent::Blue:
	default:
		return QColor("#38bdf8");
	}
}

inline const std::array<QColor, 12> &consoleScribblePalette()
{
	static const std::array<QColor, 12> kColors = {
		QColor("#38bdf8"), // Sky Blue
		QColor("#06b6d4"), // Cyan
		QColor("#14b8a6"), // Teal
		QColor("#22c55e"), // Emerald
		QColor("#84cc16"), // Lime
		QColor("#eab308"), // Gold
		QColor("#f59e0b"), // Amber
		QColor("#f97316"), // Orange
		QColor("#ef4444"), // Red
		QColor("#ec4899"), // Rose
		QColor("#a855f7"), // Purple
		QColor("#64748b"), // Slate
	};
	return kColors;
}

inline QColor consoleScribbleColor(int index)
{
	const auto &palette = consoleScribblePalette();
	int safeIdx = ((index % static_cast<int>(palette.size())) + static_cast<int>(palette.size())) %
		      static_cast<int>(palette.size());
	return palette[safeIdx];
}
