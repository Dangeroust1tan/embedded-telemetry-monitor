#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <istream>
#include <string>

#include "device/faults.hpp"
#include "networking/client_config.hpp"

namespace device {

struct SensorModel {
    double minimum;
    double nominal;
    double maximum;
    double jitter;
};

struct SensorModels {
    SensorModel temperature_c;
    SensorModel voltage_v;
    SensorModel current_a;
    SensorModel cpu_percent;
    SensorModel memory_percent;
};

struct Config {
    std::string device_id;
    std::chrono::milliseconds sample_interval;
    std::uint32_t seed;
    SensorModels sensors;
    networking::ClientConfig network{};
    FaultConfig faults{};
};

Config parse_config(std::istream& input);
Config load_config(const std::filesystem::path& path);

}  // namespace device
