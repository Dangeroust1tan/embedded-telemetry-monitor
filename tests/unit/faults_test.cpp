#include "device/faults.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <nlohmann/json.hpp>

namespace {
using namespace device;
using telemetry::Sensor;

FaultConfig config() {
    return {true,
            2,
            {{Sensor::temperature, Direction::high, 60, 70, 3},
             {Sensor::voltage, Direction::low, 4.9, 4.8, 0.04},
             {Sensor::current, Direction::high, 1.1, 1.3, 0.05}}};
}

telemetry::Readings healthy() { return {40, 5, 0.6, 30, 50}; }

TEST(FaultDetectorTest, RetainsWarningUntilHysteresisClears) {
    FaultDetector detector(config());
    auto values = healthy();
    EXPECT_EQ(detector.evaluate(values).severity, Severity::none);
    values.temperature_c = 60;
    EXPECT_EQ(detector.evaluate(values).severity, Severity::warning);
    values.temperature_c = 59;
    EXPECT_EQ(detector.evaluate(values).severity, Severity::warning);
    EXPECT_TRUE(detector.evaluate(values).changes.empty());
    values.temperature_c = 57;
    const auto cleared = detector.evaluate(values);
    EXPECT_EQ(cleared.severity, Severity::none);
    ASSERT_EQ(cleared.changes.size(), 1);
    EXPECT_EQ(cleared.changes[0].previous, Severity::warning);
}

TEST(FaultDetectorTest, CombinesFaultsAndDowngradesCriticalWithHysteresis) {
    FaultDetector detector(config());
    auto values = healthy();
    values.temperature_c = 70;
    values.voltage_v = 4.8;
    auto result = detector.evaluate(values);
    EXPECT_EQ(result.severity, Severity::critical);
    EXPECT_EQ(result.changes.size(), 2);
    values.temperature_c = 68;
    values.voltage_v = 4.85;
    EXPECT_EQ(detector.evaluate(values).severity, Severity::critical);
    values.temperature_c = 67;
    EXPECT_EQ(detector.evaluate(values).severity, Severity::warning);
    values.temperature_c = 40;
    values.voltage_v = 4.94;
    EXPECT_EQ(detector.evaluate(values).severity, Severity::none);
}

TEST(FaultDetectorTest, MissingAndInvalidReadingsAreCritical) {
    FaultDetector detector(config());
    auto values = healthy();
    values.cpu_percent = std::numeric_limits<double>::quiet_NaN();
    auto result = detector.evaluate(values);
    EXPECT_EQ(result.severity, Severity::critical);
    EXPECT_EQ(result.changes.at(0).reason, "missing_reading");
    values.cpu_percent = 101;
    EXPECT_EQ(detector.evaluate(values).changes.at(0).reason, "invalid_reading");
    values.cpu_percent = 20;
    EXPECT_EQ(detector.evaluate(values).severity, Severity::none);
}

TEST(FaultDetectorTest, RequiresConsecutiveHealthyRecoverySamples) {
    FaultDetector detector(config());
    StateMachine machine;
    detector.update_state(machine, Severity::none);
    EXPECT_EQ(machine.state(), State::normal);
    detector.update_state(machine, Severity::critical);
    detector.update_state(machine, Severity::warning);
    EXPECT_EQ(machine.state(), State::fault);
    detector.update_state(machine, Severity::none);
    EXPECT_EQ(machine.state(), State::recovering);
    detector.update_state(machine, Severity::none);
    EXPECT_EQ(machine.state(), State::recovering);
    detector.update_state(machine, Severity::warning);
    EXPECT_EQ(machine.state(), State::warning);
    detector.update_state(machine, Severity::none);
    detector.update_state(machine, Severity::none);
    detector.update_state(machine, Severity::none);
    EXPECT_EQ(machine.state(), State::normal);
}

TEST(FaultConfigTest, RejectsIncorrectThresholdsAndDuplicateSensors) {
    auto rules = nlohmann::json::parse(R"({
        "enabled":true,"recovery_samples":3,"rules":[
        {"sensor":"temperature_c","direction":"high","warning":60,"critical":70,"hysteresis":3}]})");
    EXPECT_NO_THROW(parse_fault_config(rules));
    auto bad = rules;
    bad["rules"][0]["critical"] = 50;
    EXPECT_THROW(parse_fault_config(bad), std::runtime_error);
    bad = rules;
    bad["rules"][0]["hysteresis"] = 10;
    EXPECT_THROW(parse_fault_config(bad), std::runtime_error);
    rules["rules"].push_back(rules["rules"][0]);
    EXPECT_THROW(parse_fault_config(rules), std::runtime_error);
}
}  // namespace
