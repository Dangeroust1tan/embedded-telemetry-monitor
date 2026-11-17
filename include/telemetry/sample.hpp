#pragma once

#include <chrono>
#include <cstdint>

namespace telemetry {

struct Readings {
    double temperature_c;
    double voltage_v;
    double current_a;
    double cpu_percent;
    double memory_percent;
};

struct Sample {
    std::uint64_t sequence;
    std::chrono::system_clock::time_point captured_at;
    Readings readings;
};

}  // namespace telemetry
