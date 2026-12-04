#pragma once
#include <array>
#include <stdexcept>
#include <string_view>

#include "telemetry/sample.hpp"

namespace telemetry {
enum class Sensor { temperature, voltage, current, cpu, memory };
constexpr std::array sensors{Sensor::temperature, Sensor::voltage, Sensor::current, Sensor::cpu,
                             Sensor::memory};

inline std::string_view sensor_name(Sensor sensor) {
    constexpr std::array names{"temperature_c", "voltage_v", "current_a", "cpu_percent",
                               "memory_percent"};
    return names.at(static_cast<std::size_t>(sensor));
}

inline double& reading(Readings& values, Sensor sensor) {
    switch (sensor) {
        case Sensor::temperature:
            return values.temperature_c;
        case Sensor::voltage:
            return values.voltage_v;
        case Sensor::current:
            return values.current_a;
        case Sensor::cpu:
            return values.cpu_percent;
        case Sensor::memory:
            return values.memory_percent;
    }
    throw std::out_of_range("invalid sensor");
}

inline double reading(const Readings& values, Sensor sensor) {
    auto copy = values;
    return reading(copy, sensor);
}

Sensor parse_sensor(std::string_view name);
}  // namespace telemetry
