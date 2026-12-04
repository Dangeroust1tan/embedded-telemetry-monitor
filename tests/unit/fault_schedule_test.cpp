#include "device/fault_schedule.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <nlohmann/json.hpp>

namespace {

TEST(FaultScheduleTest, AppliesExactWindowsWithoutChangingOtherSamples) {
    const auto input = nlohmann::json::parse(R"([
        {"kind":"sensor","sensor":"temperature_c","start_sample":2,"end_sample":4,"value":72},
        {"kind":"sensor","sensor":"voltage_v","start_sample":3,"end_sample":4,"value":null},
        {"kind":"disconnect","start_sample":3,"duration_ms":50}])");
    const auto schedule = device::FaultSchedule::parse(input);
    for (std::uint64_t sequence = 1; sequence <= 4; ++sequence) {
        telemetry::Sample sample{sequence, {}, {40, 5, 1, 20, 30}};
        const auto disconnect = schedule.apply(sample);
        EXPECT_EQ(sample.readings.temperature_c, sequence == 2 || sequence == 3 ? 72 : 40);
        EXPECT_EQ(std::isnan(sample.readings.voltage_v), sequence == 3);
        EXPECT_EQ(disconnect.count(), sequence == 3 ? 50 : 0);
    }
}

TEST(FaultScheduleTest, RejectsOverlappingWindowsAndInvalidKinds) {
    auto input = nlohmann::json::parse(R"([
        {"kind":"sensor","sensor":"temperature_c","start_sample":2,"end_sample":4,"value":72}])");
    input.push_back(input[0]);
    EXPECT_THROW(device::FaultSchedule::parse(input), std::runtime_error);
    input = nlohmann::json::parse(R"([{"kind":"unknown"}])");
    EXPECT_THROW(device::FaultSchedule::parse(input), std::runtime_error);
}
}  // namespace
