#include "device/sensors.hpp"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cmath>

namespace {

device::Config settings() {
    return {
        "test-device",
        std::chrono::milliseconds{10},
        123,
        {
            {20, 45, 60, 0.5},
            {4.5, 5, 5.5, 0.02},
            {0, 0.5, 2, 0.1},
            {0, 50, 100, 8},
            {0, 60, 100, 4},
        },
    };
}

auto values(const telemetry::Readings& r) {
    return std::array{r.temperature_c, r.voltage_v, r.current_a, r.cpu_percent, r.memory_percent};
}

TEST(SensorSimulatorTest, SameSeedProducesSameSequence) {
    device::SensorSimulator first(settings());
    device::SensorSimulator second(settings());
    for (int i = 0; i < 100; ++i) {
        EXPECT_EQ(values(first.sample()), values(second.sample()));
    }
}

TEST(SensorSimulatorTest, DistinctSeedsChangeReadings) {
    const auto first_settings = settings();
    auto second_settings = first_settings;
    ++second_settings.seed;
    device::SensorSimulator first(first_settings);
    device::SensorSimulator second(second_settings);
    EXPECT_NE(values(first.sample()), values(second.sample()));
}

TEST(SensorSimulatorTest, ReadingsVaryWithinConfiguredLimits) {
    const auto config = settings();
    const auto& models = config.sensors;
    const std::array ranges{models.temperature_c, models.voltage_v, models.current_a,
                            models.cpu_percent, models.memory_percent};
    device::SensorSimulator simulator(config);
    const auto first = values(simulator.sample());
    std::array<bool, ranges.size()> varied{};
    for (int i = 0; i < 2000; ++i) {
        const auto current = values(simulator.sample());
        for (std::size_t sensor = 0; sensor < ranges.size(); ++sensor) {
            EXPECT_TRUE(std::isfinite(current[sensor]));
            EXPECT_GE(current[sensor], ranges[sensor].minimum);
            EXPECT_LE(current[sensor], ranges[sensor].maximum);
            varied[sensor] = varied[sensor] || current[sensor] != first[sensor];
        }
    }
    for (const auto moving : varied) {
        EXPECT_TRUE(moving);
    }
}

}  // namespace
