#pragma once

#include <random>

#include "device/config.hpp"
#include "device/sensor_source.hpp"
#include "telemetry/sample.hpp"

namespace device {

class SensorSimulator final : public SensorSource {
   public:
    explicit SensorSimulator(const Config& config);
    telemetry::Readings sample() override;

   private:
    double step(const SensorModel& model, double previous, double target, double response);

    SensorModels models_;
    std::mt19937 rng_;
    telemetry::Readings readings_;
};

}  // namespace device
