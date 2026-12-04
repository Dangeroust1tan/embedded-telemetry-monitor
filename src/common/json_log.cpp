#include "telemetry/json_log.hpp"

#include <ctime>
#include <iomanip>
#include <locale>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "common/time.hpp"

namespace telemetry {
namespace {

using nlohmann::json;
using std::chrono::system_clock;

json record(std::string_view type, const std::string& id, device::State state,
            system_clock::time_point at) {
    return {{"type", type},
            {"device_id", id},
            {"state", device::state_name(state)},
            {"timestamp", common::utc_timestamp(at)}};
}

void write_line(std::ostream& output, const json& value) {
    output << value.dump() << '\n' << std::flush;
    if (!output) {
        throw std::runtime_error("could not write diagnostic log");
    }
}

}  // namespace

JsonLog::JsonLog(std::ostream& output, std::string device_id, Sink sink)
    : output_(output), device_id_(std::move(device_id)), sink_(std::move(sink)) {}

void JsonLog::write(const nlohmann::json& entry) {
    write_line(output_, entry);
    if (sink_) {
        sink_(entry);
    }
}

void JsonLog::started() {
    auto entry = record("lifecycle", device_id_, device::State::initializing, system_clock::now());
    entry["event"] = "started";
    write(entry);
}

void JsonLog::transition(device::State from, device::State to, device::Event event,
                         std::string_view reason, system_clock::time_point at) {
    auto entry = record("state_transition", device_id_, to, at);
    entry["previous_state"] = device::state_name(from);
    entry["event"] = device::event_name(event);
    entry["reason"] = reason;
    write(entry);
}

void JsonLog::telemetry(const Sample& sample, device::State state) {
    auto entry = record("telemetry", device_id_, state, sample.captured_at);
    const auto& values = sample.readings;
    entry["sequence"] = sample.sequence;
    entry["readings"] = {
        {"temperature_c", values.temperature_c},   {"voltage_v", values.voltage_v},
        {"current_a", values.current_a},           {"cpu_percent", values.cpu_percent},
        {"memory_percent", values.memory_percent},
    };
    write(entry);
}

void JsonLog::fault(const Sample& sample, device::State state, const device::FaultChange& change) {
    auto entry = record("fault_event", device_id_, state, sample.captured_at);
    entry["sequence"] = sample.sequence;
    entry["detected_at"] = common::utc_timestamp();
    entry["sensor"] = sensor_name(change.sensor);
    entry["severity"] = device::severity_name(change.severity);
    entry["previous_severity"] = device::severity_name(change.previous);
    entry["action"] = change.severity == device::Severity::none   ? "cleared"
                      : change.previous == device::Severity::none ? "activated"
                                                                  : "severity_changed";
    entry["reason"] =
        change.severity == device::Severity::none ? "conditions_cleared" : change.reason;
    write(entry);
}

void JsonLog::injection(const Sample& sample, device::State state,
                        std::chrono::milliseconds duration) {
    auto entry = record("injection", device_id_, state, sample.captured_at);
    entry["sequence"] = sample.sequence;
    entry["kind"] = "disconnect";
    entry["duration_ms"] = duration.count();
    write(entry);
}

}  // namespace telemetry
