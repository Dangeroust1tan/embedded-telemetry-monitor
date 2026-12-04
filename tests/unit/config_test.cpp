#include "device/config.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

constexpr auto fixture = R"({
    "device_id": "test-device",
    "sample_interval_ms": 37,
    "seed": 4294967295,
    "sensors": {
        "temperature_c": {"minimum": 20, "nominal": 42, "maximum": 65, "jitter": 1},
        "voltage_v": {"minimum": 4, "nominal": 5, "maximum": 6, "jitter": 0.1},
        "current_a": {"minimum": 0, "nominal": 1, "maximum": 2, "jitter": 0.1},
        "cpu_percent": {"minimum": 0, "nominal": 20, "maximum": 100, "jitter": 5},
        "memory_percent": {"minimum": 0, "nominal": 50, "maximum": 95, "jitter": 1}
    }
})";

device::Config parse(const std::string& text) {
    std::istringstream input(text);
    return device::parse_config(input);
}

TEST(ConfigTest, LoadsDeviceSettingsAndSensorUnits) {
    const auto config = parse(fixture);
    EXPECT_EQ(config.device_id, "test-device");
    EXPECT_EQ(config.sample_interval.count(), 37);
    EXPECT_EQ(config.seed, std::numeric_limits<std::uint32_t>::max());
    EXPECT_DOUBLE_EQ(config.sensors.temperature_c.nominal, 42.0);
    EXPECT_DOUBLE_EQ(config.sensors.voltage_v.nominal, 5.0);
    EXPECT_DOUBLE_EQ(config.sensors.current_a.nominal, 1.0);
    EXPECT_DOUBLE_EQ(config.sensors.cpu_percent.nominal, 20.0);
    EXPECT_DOUBLE_EQ(config.sensors.memory_percent.maximum, 95.0);
}

TEST(ConfigTest, RejectsMalformedJsonAndWrongRoot) {
    EXPECT_THROW(parse("{"), std::runtime_error);
    EXPECT_THROW(parse("[]"), std::runtime_error);
    EXPECT_THROW(parse("{}"), std::runtime_error);
    EXPECT_THROW(parse(std::string(fixture) + " false"), std::runtime_error);
}

struct InvalidField {
    const char* name;
    std::string_view before;
    std::string_view after;
    std::string_view diagnostic;
};

void PrintTo(const InvalidField& field, std::ostream* output) { *output << field.name; }

class InvalidConfigTest : public testing::TestWithParam<InvalidField> {};

TEST_P(InvalidConfigTest, ReportsInvalidField) {
    const auto& [name, before, after, diagnostic] = GetParam();
    SCOPED_TRACE(name);
    std::string input = fixture;
    const auto offset = input.find(before);
    ASSERT_NE(offset, std::string::npos);
    input.replace(offset, before.size(), after);
    try {
        parse(input);
        ADD_FAILURE() << "Accepted invalid field " << after;
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string_view(error.what()).find(diagnostic), std::string_view::npos);
    }
}

INSTANTIATE_TEST_SUITE_P(
    Validation, InvalidConfigTest,
    testing::Values(
        InvalidField{"UnsafeId", R"("test-device")", R"("bad id")", "device_id"},
        InvalidField{"EmptyId", R"("test-device")", R"("")", "device_id"},
        InvalidField{"ZeroInterval", R"("sample_interval_ms": 37)", R"("sample_interval_ms": 0)",
                     "sample_interval_ms"},
        InvalidField{"LargeInterval", R"("sample_interval_ms": 37)",
                     R"("sample_interval_ms": 60001)", "sample_interval_ms"},
        InvalidField{"FractionalInterval", R"("sample_interval_ms": 37)",
                     R"("sample_interval_ms": 1.5)", "sample_interval_ms"},
        InvalidField{"SeedOverflow", "4294967295", "4294967296", "seed"},
        InvalidField{"NegativeSeed", "4294967295", "-1", "seed"},
        InvalidField{"NominalAboveMax", R"("nominal": 42)", R"("nominal": 100)",
                     "sensors.temperature_c"},
        InvalidField{"NegativeVoltage", R"("minimum": 4)", R"("minimum": -1)", "sensors.voltage_v"},
        InvalidField{"CpuAbove100", R"("maximum": 100)", R"("maximum": 101)",
                     "sensors.cpu_percent"},
        InvalidField{"ExcessJitter", R"("jitter": 5)", R"("jitter": 101)",
                     "sensors.cpu_percent.jitter"},
        InvalidField{"UnknownField", R"("jitter": 5)", R"("jiter": 5)",
                     "sensors.cpu_percent.jiter"},
        InvalidField{"MissingField", R"(, "jitter": 5)", "", "sensors.cpu_percent.jitter"}));

}  // namespace
