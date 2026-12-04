#pragma once

#include <array>
#include <cstddef>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

#include "device/state_machine.hpp"
#include "telemetry/sensor.hpp"

namespace device {
enum class Severity { none, warning, critical };
enum class Direction { high, low };

struct FaultRule {
    telemetry::Sensor sensor;
    Direction direction;
    double warning;
    double critical;
    double hysteresis;
};

struct FaultConfig {
    bool enabled = false;
    std::size_t recovery_samples = 3;
    std::vector<FaultRule> rules;
};

struct FaultChange {
    telemetry::Sensor sensor;
    Severity previous;
    Severity severity;
    std::string reason;
};

struct FaultResult {
    Severity severity = Severity::none;
    std::vector<FaultChange> changes;
};

std::string_view severity_name(Severity severity);
FaultConfig parse_fault_config(const nlohmann::json& value);

class FaultDetector {
   public:
    explicit FaultDetector(FaultConfig config);
    FaultResult evaluate(const telemetry::Readings& values);
    void update_state(StateMachine& machine, Severity severity);

   private:
    FaultConfig config_;
    std::array<Severity, 5> active_{};
    std::array<std::string, 5> reasons_{};
    std::size_t healthy_samples_ = 0;
};
}  // namespace device
