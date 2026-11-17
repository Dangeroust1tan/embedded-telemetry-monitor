#pragma once

#include <random>

#include "device/config.hpp"
#include "telemetry/sample.hpp"

namespace device {

class SensorSimulator {
public:
    explicit SensorSimulator(const Config& config);
    telemetry::Readings sample();

private:
    double step(const SensorModel& model, double previous, double target, double response);

    SensorModels models_;
    std::mt19937 rng_;
    telemetry::Readings readings_;
};

}  // namespace device
