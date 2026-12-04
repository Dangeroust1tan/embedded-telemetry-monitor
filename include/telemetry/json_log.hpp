#pragma once

#include <chrono>
#include <functional>
#include <nlohmann/json.hpp>
#include <ostream>
#include <string>
#include <string_view>

#include "device/faults.hpp"
#include "device/state_machine.hpp"
#include "telemetry/sample.hpp"

namespace telemetry {

class JsonLog {
   public:
    using Sink = std::function<void(const nlohmann::json&)>;
    JsonLog(std::ostream& output, std::string device_id, Sink sink = {});

    void started();
    void transition(device::State from, device::State to, device::Event event,
                    std::string_view reason, std::chrono::system_clock::time_point at);
    void telemetry(const Sample& sample, device::State state);
    void fault(const Sample& sample, device::State state, const device::FaultChange& change);
    void injection(const Sample& sample, device::State state, std::chrono::milliseconds duration);

   private:
    void write(const nlohmann::json& entry);
    std::ostream& output_;
    std::string device_id_;
    Sink sink_;
};

}  // namespace telemetry
