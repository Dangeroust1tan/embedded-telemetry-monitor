#include "device/fault_schedule.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>

#include "common/settings.hpp"

namespace device {

FaultSchedule FaultSchedule::parse(const nlohmann::json& input) {
    if (!input.is_array() || input.size() > 64) {
        throw std::runtime_error("fault schedule must be an array of at most 64 entries");
    }
    FaultSchedule result;
    for (const auto& entry : input) {
        const auto kind = common::text(entry, "kind", 32);
        if (kind == "sensor") {
            common::keys(entry, {"kind", "sensor", "start_sample", "end_sample", "value"},
                         "injection");
            const auto sensor = telemetry::parse_sensor(common::text(entry, "sensor"));
            const auto start = common::integer(entry, "start_sample", 1, 1000000000);
            const auto end = common::integer(entry, "end_sample", 2, 1000000001);
            const auto value = entry.at("value").is_null()
                                   ? std::numeric_limits<double>::quiet_NaN()
                                   : common::number(entry, "value");
            if (start >= end || (std::isfinite(value) && std::abs(value) > 1.0e6)) {
                throw std::runtime_error("invalid sensor injection window or value");
            }
            for (const auto& previous : result.sensors_) {
                if (previous.sensor == sensor && start < previous.end && end > previous.start) {
                    throw std::runtime_error("overlapping injections for one sensor");
                }
            }
            result.sensors_.push_back({sensor, start, end, value});
        } else if (kind == "disconnect") {
            common::keys(entry, {"kind", "start_sample", "duration_ms"}, "disconnect injection");
            const auto start = common::integer(entry, "start_sample", 1, 1000000000);
            for (const auto& previous : result.disconnects_) {
                if (previous.start == start) {
                    throw std::runtime_error("duplicate disconnect sample");
                }
            }
            result.disconnects_.push_back({start, std::chrono::milliseconds(common::integer(
                                                      entry, "duration_ms", 10, 60000))});
        } else {
            throw std::runtime_error("unknown injection kind " + kind);
        }
    }
    return result;
}

FaultSchedule FaultSchedule::load(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open fault schedule " + path.string());
    }
    return parse(nlohmann::json::parse(input));
}

std::chrono::milliseconds FaultSchedule::apply(telemetry::Sample& sample) const {
    for (const auto& injection : sensors_) {
        if (sample.sequence >= injection.start && sample.sequence < injection.end) {
            telemetry::reading(sample.readings, injection.sensor) = injection.value;
        }
    }
    std::chrono::milliseconds disconnect{0};
    for (const auto& injection : disconnects_) {
        if (injection.start == sample.sequence) {
            disconnect = injection.duration;
        }
    }
    return disconnect;
}

}  // namespace device
