#include "device/sensors.hpp"

#include <algorithm>

namespace device {

SensorSimulator::SensorSimulator(const Config& config)
    : models_(config.sensors),
      rng_(config.seed),
      readings_{models_.temperature_c.nominal, models_.voltage_v.nominal,
                models_.current_a.nominal, models_.cpu_percent.nominal,
                models_.memory_percent.nominal} {}

double SensorSimulator::step(const SensorModel& model, double previous,
                             double target, double response) {
    const double noise = 2.0 * (static_cast<double>(rng_()) / std::mt19937::max()) - 1.0;
    return std::clamp(previous + response * (target - previous) + model.jitter * noise,
                      model.minimum, model.maximum);
}

telemetry::Readings SensorSimulator::sample() {
    const auto& cpu = models_.cpu_percent;
    const auto& memory = models_.memory_percent;
    const auto& current = models_.current_a;
    const auto& voltage = models_.voltage_v;
    const auto& temperature = models_.temperature_c;

    readings_.cpu_percent = step(cpu, readings_.cpu_percent, cpu.nominal, 0.25);
    const double load_delta = (readings_.cpu_percent - cpu.nominal) / 100.0;
    readings_.memory_percent = step(memory, readings_.memory_percent, memory.nominal, 0.10);
    readings_.current_a = step(current, readings_.current_a,
                               current.nominal + 0.5 * (current.maximum - current.minimum) * load_delta,
                               0.45);
    readings_.voltage_v = step(voltage, readings_.voltage_v,
                               voltage.nominal - 0.4 * (voltage.maximum - voltage.minimum) * load_delta,
                               0.50);
    readings_.temperature_c = step(temperature, readings_.temperature_c,
                                   temperature.nominal + 0.7 * (temperature.maximum - temperature.minimum) * load_delta,
                                   0.08);
    return readings_;
}

}  // namespace device
