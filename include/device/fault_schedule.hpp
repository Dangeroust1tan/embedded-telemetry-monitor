#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <vector>

#include "telemetry/sensor.hpp"

namespace device {

struct SensorInjection {
    telemetry::Sensor sensor;
    std::uint64_t start;
    std::uint64_t end;
    double value;
};

struct DisconnectInjection {
    std::uint64_t start;
    std::chrono::milliseconds duration;
};

class FaultSchedule {
   public:
    static FaultSchedule parse(const nlohmann::json& input);
    static FaultSchedule load(const std::filesystem::path& path);
    std::chrono::milliseconds apply(telemetry::Sample& sample) const;

   private:
    std::vector<SensorInjection> sensors_;
    std::vector<DisconnectInjection> disconnects_;
};

}  // namespace device
