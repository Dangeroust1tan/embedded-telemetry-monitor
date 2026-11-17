#include "telemetry/json_log.hpp"

#include <ctime>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

namespace telemetry {
namespace {

using nlohmann::json;
using std::chrono::system_clock;

std::string utc_timestamp(system_clock::time_point at) {
    const auto whole_seconds = std::chrono::floor<std::chrono::seconds>(at);
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(at - whole_seconds);
    const std::time_t seconds = system_clock::to_time_t(whole_seconds);
    std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc, &seconds) != 0) {
#else
    if (gmtime_r(&seconds, &utc) == nullptr) {
#endif
        throw std::runtime_error("could not convert timestamp to UTC");
    }

    std::ostringstream timestamp;
    timestamp.imbue(std::locale::classic());
    timestamp << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S") << '.'
              << std::setw(3) << std::setfill('0') << millis.count() << 'Z';
    return timestamp.str();
}

json record(std::string_view type, const std::string& id, device::State state,
            system_clock::time_point at) {
    return {{"type", type}, {"device_id", id}, {"state", device::state_name(state)},
            {"timestamp", utc_timestamp(at)}};
}

void write_line(std::ostream& output, const json& value) {
    output << value.dump() << '\n' << std::flush;
    if (!output) {
        throw std::runtime_error("could not write diagnostic log");
    }
}

}  // namespace

JsonLog::JsonLog(std::ostream& output, std::string device_id)
    : output_(output), device_id_(std::move(device_id)) {}

void JsonLog::started() {
    auto entry = record("lifecycle", device_id_, device::State::initializing, system_clock::now());
    entry["event"] = "started";
    write_line(output_, entry);
}

void JsonLog::transition(device::State from, device::State to, device::Event event,
                         std::string_view reason, system_clock::time_point at) {
    auto entry = record("state_transition", device_id_, to, at);
    entry["previous_state"] = device::state_name(from);
    entry["event"] = device::event_name(event);
    entry["reason"] = reason;
    write_line(output_, entry);
}

void JsonLog::telemetry(const Sample& sample, device::State state) {
    auto entry = record("telemetry", device_id_, state, sample.captured_at);
    const auto& values = sample.readings;
    entry["sequence"] = sample.sequence;
    entry["readings"] = {
        {"temperature_c", values.temperature_c},
        {"voltage_v", values.voltage_v},
        {"current_a", values.current_a},
        {"cpu_percent", values.cpu_percent},
        {"memory_percent", values.memory_percent},
    };
    write_line(output_, entry);
}

}  // namespace telemetry
