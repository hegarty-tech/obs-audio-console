#include "ConsoleTrackLevel.hpp"

#include <cmath>

namespace {
constexpr float kHalfPi = 1.57079632679f;
constexpr const char *kOwnVolume = "console_own_volume";
constexpr const char *kOwnBalance = "console_own_balance";
constexpr const char *kAppliedVolume = "console_applied_volume";
constexpr const char *kAppliedBalance = "console_applied_balance";

thread_local bool t_applying = false;

bool isCentered(float balance)
{
	return balance >= 0.49f && balance <= 0.51f; // OBS skips balancing in this range
}

bool isNeutral(const ConsoleLevel &level)
{
	return level.volume == 1.0f && isCentered(level.balance);
}

bool sameValue(double a, double b)
{
	return std::abs(a - b) <= 1e-7 + 1e-4 * std::abs(b);
}

/* OBS balances audio only when its output is stereo. */
bool isStereoOutput()
{
	obs_audio_info info = {};
	return !obs_get_audio_info(&info) || info.speakers == SPEAKERS_STEREO;
}
} // namespace

std::array<float, 2> consoleBalanceGains(float balance)
{
	if (isCentered(balance))
		return {1.0f, 1.0f};
	return {std::sin((1.0f - balance) * kHalfPi), std::sin(balance * kHalfPi)};
}

ConsoleLevel consoleUnderMain(const ConsoleLevel &own, const ConsoleLevel &main, bool stereo)
{
	ConsoleLevel out{own.volume * main.volume, own.balance};
	if (!stereo || isCentered(main.balance))
		return out;
	if (isCentered(own.balance)) {
		out.balance = main.balance;
		return out;
	}
	const auto a = consoleBalanceGains(own.balance);
	const auto b = consoleBalanceGains(main.balance);
	const float left = a[0] * b[0];
	const float right = a[1] * b[1];
	const float size = std::hypot(left, right);
	if (size < 1e-5f) {
		out.volume = 0.0f; // panned to opposite sides
		return out;
	}
	out.balance = std::atan2(right, left) / kHalfPi;
	out.volume *= isCentered(out.balance) ? (left + right) * 0.5f : size;
	return out;
}

ConsoleTrackLevel::ConsoleTrackLevel(obs_source_t *source, const ConsoleLevel &main)
	: m_source(OBSGetWeakRef(source)),
	  m_main(main)
{
	m_applied = {obs_source_get_volume(source), obs_source_get_balance_value(source)};
	m_own = m_applied;

	// OBS copies volume but not balance to a duplicated source, so check them separately.
	OBSDataAutoRelease priv = obs_source_get_private_settings(source);
	if (obs_data_has_user_value(priv, kOwnVolume) &&
	    sameValue(obs_data_get_double(priv, kAppliedVolume), m_applied.volume))
		m_own.volume = static_cast<float>(obs_data_get_double(priv, kOwnVolume));
	if (obs_data_has_user_value(priv, kOwnBalance) &&
	    sameValue(obs_data_get_double(priv, kAppliedBalance), m_applied.balance))
		m_own.balance = static_cast<float>(obs_data_get_double(priv, kOwnBalance));
	apply();
}

bool ConsoleTrackLevel::isApplying()
{
	return t_applying;
}

void ConsoleTrackLevel::setMain(const ConsoleLevel &main)
{
	m_main = main;
	apply();
}

void ConsoleTrackLevel::setOwnVolume(float volume)
{
	m_own.volume = volume;
	apply();
}

void ConsoleTrackLevel::setOwnBalance(float balance)
{
	m_own.balance = balance;
	apply();
}

void ConsoleTrackLevel::volumeChangedElsewhere(float volume)
{
	const float gain = consoleUnderMain({1.0f, m_own.balance}, m_main, isStereoOutput()).volume;
	m_applied.volume = volume;
	if (gain > 1e-5f) {
		m_own.volume = volume / gain;
		remember();
	} else if (volume > 0.0f) {
		m_own.volume = volume; // Main is all the way down: keep the setting, stay silent
		apply();
	}
}

void ConsoleTrackLevel::balanceChangedElsewhere(float balance)
{
	m_applied.balance = balance;
	m_own.balance = balance;
	apply();
}

void ConsoleTrackLevel::apply()
{
	OBSSource source = OBSGetStrongRef(m_source);
	if (!source)
		return;
	const ConsoleLevel next = consoleUnderMain(m_own, m_main, isStereoOutput());
	t_applying = true;
	if (next.volume != m_applied.volume)
		obs_source_set_volume(source, next.volume);
	if (next.balance != m_applied.balance)
		obs_source_set_balance_value(source, next.balance);
	t_applying = false;
	m_applied = next;
	remember();
}

void ConsoleTrackLevel::remember()
{
	OBSSource source = OBSGetStrongRef(m_source);
	if (!source)
		return;
	OBSDataAutoRelease priv = obs_source_get_private_settings(source);
	if (isNeutral(m_main)) {
		for (const char *key : {kOwnVolume, kOwnBalance, kAppliedVolume, kAppliedBalance})
			obs_data_erase(priv, key);
		return;
	}
	obs_data_set_double(priv, kOwnVolume, m_own.volume);
	obs_data_set_double(priv, kOwnBalance, m_own.balance);
	obs_data_set_double(priv, kAppliedVolume, m_applied.volume);
	obs_data_set_double(priv, kAppliedBalance, m_applied.balance);
}
