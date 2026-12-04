#pragma once

#include <chrono>
#include <ostream>
#include <string>
#include <string_view>
#include <functional>
#include <nlohmann/json.hpp>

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

private:
    void write(const nlohmann::json& entry);
    std::ostream& output_;
    std::string device_id_;
    Sink sink_;
};

}  // namespace telemetry
