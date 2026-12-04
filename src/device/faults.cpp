#include "device/faults.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

#include "common/settings.hpp"

namespace telemetry {
Sensor parse_sensor(std::string_view name) {
    for (const auto sensor : sensors) {
        if (sensor_name(sensor) == name) {
            return sensor;
        }
    }
    throw std::runtime_error("unknown sensor " + std::string(name));
}
}  // namespace telemetry

namespace device {
namespace {

Severity evaluate_rule(const FaultRule& rule, double value, Severity previous) {
    // Normalize low-threshold rules so the same hysteresis logic applies to both directions.
    const double direction = rule.direction == Direction::high ? 1.0 : -1.0;
    const double reading = value * direction;
    const double warning = rule.warning * direction;
    const double critical = rule.critical * direction;
    if (reading >= critical ||
        (previous == Severity::critical && reading > critical - rule.hysteresis)) {
        return Severity::critical;
    }
    if (reading >= warning || (previous != Severity::none && reading > warning - rule.hysteresis)) {
        return Severity::warning;
    }
    return Severity::none;
}

bool invalid(telemetry::Sensor sensor, double value) {
    if (!std::isfinite(value)) {
        return true;
    }
    // Physical representation limits. Operating thresholds remain configurable.
    switch (sensor) {
        case telemetry::Sensor::temperature:
            return value < -273.15 || value > 1.0e6;
        case telemetry::Sensor::voltage:
        case telemetry::Sensor::current:
            return value < 0 || value > 1.0e6;
        case telemetry::Sensor::cpu:
        case telemetry::Sensor::memory:
            return value < 0 || value > 100;
    }
    return true;
}

}  // namespace

std::string_view severity_name(Severity severity) {
    switch (severity) {
        case Severity::none:
            return "none";
        case Severity::warning:
            return "warning";
        case Severity::critical:
            return "critical";
    }
    return "unknown";
}

FaultConfig parse_fault_config(const nlohmann::json& value) {
    common::keys(value, {"enabled", "recovery_samples", "rules"}, "faults");
    FaultConfig result;
    if (!value.at("enabled").is_boolean()) {
        throw std::runtime_error("faults.enabled requires a boolean");
    }
    result.enabled = value.at("enabled").get<bool>();
    result.recovery_samples = common::integer(value, "recovery_samples", 1, 10000);
    const auto& rules = value.at("rules");
    if (!rules.is_array() || rules.empty() || rules.size() > 5) {
        throw std::runtime_error("faults.rules requires one to five rules");
    }
    std::set<telemetry::Sensor> seen;
    for (const auto& item : rules) {
        common::keys(item, {"sensor", "direction", "warning", "critical", "hysteresis"},
                     "fault rule");
        const auto sensor = telemetry::parse_sensor(common::text(item, "sensor"));
        const auto direction = common::text(item, "direction");
        if ((direction != "high" && direction != "low") || !seen.insert(sensor).second) {
            throw std::runtime_error("rules require high/low directions and unique sensors");
        }
        FaultRule rule{sensor, direction == "high" ? Direction::high : Direction::low,
                       common::number(item, "warning"), common::number(item, "critical"),
                       common::number(item, "hysteresis")};
        const auto gap = rule.direction == Direction::high ? rule.critical - rule.warning
                                                           : rule.warning - rule.critical;
        if (gap <= 0 || rule.hysteresis <= 0 || rule.hysteresis >= gap) {
            throw std::runtime_error("threshold order or hysteresis is invalid");
        }
        result.rules.push_back(rule);
    }
    return result;
}

FaultDetector::FaultDetector(FaultConfig config) : config_(std::move(config)) {}

FaultResult FaultDetector::evaluate(const telemetry::Readings& values) {
    FaultResult result;
    if (!config_.enabled) {
        return result;
    }
    for (const auto sensor : telemetry::sensors) {
        const auto index = static_cast<std::size_t>(sensor);
        const auto value = telemetry::reading(values, sensor);
        Severity severity = Severity::none;
        std::string reason;
        if (invalid(sensor, value)) {
            severity = Severity::critical;
            reason = std::isfinite(value) ? "invalid_reading" : "missing_reading";
        } else {
            const auto rule =
                std::find_if(config_.rules.begin(), config_.rules.end(),
                             [sensor](const auto& entry) { return entry.sensor == sensor; });
            if (rule != config_.rules.end()) {
                severity = evaluate_rule(*rule, value, active_[index]);
                if (severity != Severity::none) {
                    reason = "threshold";
                }
            }
        }
        if (severity != active_[index] || reason != reasons_[index]) {
            result.changes.push_back({sensor, active_[index], severity, reason});
        }
        active_[index] = severity;
        reasons_[index] = reason;
        result.severity = std::max(result.severity, severity);
    }
    return result;
}

void FaultDetector::update_state(StateMachine& machine, Severity severity) {
    if (severity == Severity::critical) {
        healthy_samples_ = 0;
        machine.apply(Event::critical_detected);
    } else if (severity == Severity::warning) {
        healthy_samples_ = 0;
        machine.apply(Event::warning_detected);
    } else if (machine.state() == State::warning || machine.state() == State::fault) {
        machine.apply(Event::conditions_cleared);
        healthy_samples_ = 0;
    } else if (machine.state() == State::recovering) {
        if (++healthy_samples_ >= config_.recovery_samples) {
            machine.apply(Event::recovery_confirmed);
        }
    } else {
        machine.apply(Event::valid_sample);
    }
}
}  // namespace device
