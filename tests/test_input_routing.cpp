#include "ConsoleInputRouting.hpp"
#include "check.hpp"

#include <map>

using namespace ConsoleInputRouting;

static bool hasKey(obs_data_t *d, int output)
{
	return obs_data_has_user_value(d, channelKey("dev", output).c_str());
}

static long long key(obs_data_t *d, int output)
{
	return obs_data_get_int(d, channelKey("dev", output).c_str());
}

static void sanitize()
{
	CHECK(sanitizeDeviceId("com.rogueamoeba.Loopback:01234567-89AB") == "comrogueamoebaLoopback_01234567_89AB");
	CHECK(sanitizeDeviceId("a b_c-d:e,f") == "a_b_c_d_ef");
	CHECK(sanitizeDeviceId(std::string(10, 'x') + std::string(64, 'y')) == std::string(64, 'y'));
	CHECK(channelKey("AB1C23456789", 2) == "output-AB1C23456789-2");
}

static void build_update()
{
	{
		OBSDataAutoRelease d = buildUpdate("dev", Channels{Mode::Mono, 3}, 2);
		CHECK(std::string(obs_data_get_string(d, "device_id")) == "dev");
		CHECK(obs_data_has_user_value(d, "enable_downmix"));
		CHECK(!obs_data_get_bool(d, "enable_downmix"));
		CHECK(key(d, 1) == 3);
		CHECK(key(d, 2) == 3);
		CHECK(!hasKey(d, 3));
	}
	{
		OBSDataAutoRelease d = buildUpdate("dev", Channels{Mode::Pair, 3}, 2);
		CHECK(std::string(obs_data_get_string(d, "device_id")) == "dev");
		CHECK(obs_data_has_user_value(d, "enable_downmix"));
		CHECK(!obs_data_get_bool(d, "enable_downmix"));
		CHECK(key(d, 1) == 3);
		CHECK(key(d, 2) == 4);
	}
	{
		OBSDataAutoRelease d = buildUpdate("dev", Channels{Mode::Mono, 3}, 1);
		CHECK(std::string(obs_data_get_string(d, "device_id")) == "dev");
		CHECK(key(d, 1) == 3);
		CHECK(!hasKey(d, 2));
	}
	{
		OBSDataAutoRelease d = buildUpdate("dev", Channels{Mode::Mono, 3}, 6);
		CHECK(std::string(obs_data_get_string(d, "device_id")) == "dev");
		CHECK(key(d, 1) == 3);
		CHECK(key(d, 2) == 3);
		for (int out = 3; out <= 6; ++out)
			CHECK(key(d, out) == -1);
	}
	{
		OBSDataAutoRelease d = buildUpdate("dev", Channels{}, 2);
		CHECK(std::string(obs_data_get_string(d, "device_id")) == "dev");
		CHECK(obs_data_get_bool(d, "enable_downmix"));
		CHECK(!hasKey(d, 1));
		CHECK(!hasKey(d, 2));
	}
	{
		OBSDataAutoRelease d = buildUpdate("dev", std::nullopt, 2);
		CHECK(std::string(obs_data_get_string(d, "device_id")) == "dev");
		CHECK(!obs_data_has_user_value(d, "enable_downmix"));
		CHECK(!hasKey(d, 1));
		CHECK(!hasKey(d, 2));
	}
}

static Channels read(bool downmix, const std::map<int, int> &keys, int obsChannels = 2)
{
	OBSDataAutoRelease d = obs_data_create();
	obs_data_set_bool(d, "enable_downmix", downmix);
	for (const auto &[output, input] : keys)
		obs_data_set_int(d, channelKey("dev", output).c_str(), input);
	return readChannels(d, "dev", obsChannels);
}

static void read_channels()
{
	CHECK((read(true, {{1, 3}, {2, 3}}) == Channels{}));
	CHECK((read(false, {{1, 3}, {2, 3}}) == Channels{Mode::Mono, 3}));
	CHECK((read(false, {{1, 3}, {2, 4}}) == Channels{Mode::Pair, 3}));
	CHECK((read(false, {{1, 2}, {2, 3}}) == Channels{Mode::Custom, 0}));
	CHECK((read(false, {{1, 4}, {2, 3}}) == Channels{Mode::Custom, 0}));
	CHECK((read(false, {}) == Channels{Mode::Custom, 0}));
	CHECK((read(false, {{1, 3}}, 1) == Channels{Mode::Mono, 3}));
	CHECK((read(false, {{1, 3}, {2, 3}, {3, 5}}, 6) == Channels{Mode::Custom, 0}));
	CHECK((read(false, {{1, 3}, {2, 3}, {3, -1}}, 6) == Channels{Mode::Mono, 3}));
}

static void reads_out_of_range()
{
	CHECK((read(false, {{1, 99}, {2, 99}}) == Channels{Mode::Mono, 99}));
}

static void suffix()
{
	CHECK(channelSuffix(Channels{}).empty());
	CHECK((channelSuffix(Channels{Mode::Mono, 3}) == "3"));
	CHECK((channelSuffix(Channels{Mode::Pair, 3}) == "3-4"));
	CHECK((channelSuffix(Channels{Mode::Custom, 0}) == "custom"));
}

static void input_label()
{
	CHECK(inputLabel(2, "") == "Input 2");
	CHECK(inputLabel(1, "1") == "Input 1");
	CHECK(inputLabel(3, "Line In 3") == "Line In 3");
}

int main()
{
	sanitize();
	build_update();
	read_channels();
	reads_out_of_range();
	suffix();
	input_label();
	return g_failures ? 1 : 0;
}
