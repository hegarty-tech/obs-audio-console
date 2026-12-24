#pragma once

#include <obs.hpp>

#include <array>

struct ConsoleLevel {
	float volume = 1.0f;  // linear
	float balance = 0.5f; // 0 = left, 0.5 = center, 1 = right
};

/* Left/right gain OBS applies for a balance value. */
std::array<float, 2> consoleBalanceGains(float balance);

/* The single level that sounds like a track's own level followed by Main. */
ConsoleLevel consoleUnderMain(const ConsoleLevel &own, const ConsoleLevel &main, bool stereo = true);

/* Keeps a track's own level apart from Main. OBS has no master volume, so the source is given the
 * combination while the console shows only the track's own setting. UI thread only. */
class ConsoleTrackLevel {
public:
	ConsoleTrackLevel(obs_source_t *source, const ConsoleLevel &main);

	const ConsoleLevel &own() const { return m_own; }
	const ConsoleLevel &applied() const { return m_applied; } // what the source was given

	void setMain(const ConsoleLevel &main);
	void setOwnVolume(float volume);
	void setOwnBalance(float balance);

	/* The source was changed outside the console (OBS mixer, websocket, ...). */
	void volumeChangedElsewhere(float volume);
	void balanceChangedElsewhere(float balance);

	/* True on this thread while the console itself writes to a source, i.e. inside the source's signals. */
	static bool isApplying();

private:
	void apply();
	void remember();

	OBSWeakSource m_source;
	ConsoleLevel m_own;
	ConsoleLevel m_main;
	ConsoleLevel m_applied;
};
