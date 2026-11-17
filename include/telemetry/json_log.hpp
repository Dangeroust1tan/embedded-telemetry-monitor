#pragma once

#include <chrono>
#include <ostream>
#include <string>
#include <string_view>

#include "device/state_machine.hpp"
#include "telemetry/sample.hpp"

namespace telemetry {

class JsonLog {
public:
    JsonLog(std::ostream& output, std::string device_id);

    void started();
    void transition(device::State from, device::State to, device::Event event,
                    std::string_view reason, std::chrono::system_clock::time_point at);
    void telemetry(const Sample& sample, device::State state);

private:
    std::ostream& output_;
    std::string device_id_;
};

}  // namespace telemetry
