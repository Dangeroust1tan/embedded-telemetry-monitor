#include "telemetry/protocol.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <stdexcept>

#include "common/time.hpp"

namespace telemetry {
namespace {

void require(bool condition, const char* detail) {
    if (!condition) {
        throw std::runtime_error(std::string("invalid protocol message: ") + detail);
    }
}

bool positive_integer(const Json& value) {
    return value.is_number_integer() &&
           (value.is_number_unsigned() ? value.get<std::uint64_t>() > 0
                                       : value.get<std::int64_t>() > 0);
}

}  // namespace

bool valid_device_id(const std::string& id) {
    return !id.empty() && id.size() <= 64 && std::all_of(id.begin(), id.end(), [](char ch) {
        return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
               ch == '_' || ch == '-';
    });
}

bool valid_state(const std::string& state) {
    constexpr std::array states{"INITIALIZING", "NORMAL",     "WARNING",
                                "FAULT",        "RECOVERING", "OFFLINE"};
    return std::find(states.begin(), states.end(), state) != states.end();
}

Json envelope(const std::string& type, const std::string& id, const std::string& session,
              std::uint64_t message_sequence, const std::string& state) {
    return {{"protocol_version", protocol_version},
            {"type", type},
            {"device_id", id},
            {"session_id", session},
            {"message_seq", message_sequence},
            {"timestamp", common::utc_timestamp()},
            {"state", state}};
}

Json parse_message(std::string_view payload) {
    std::array<std::set<std::string>, 18> seen_keys;
    return Json::parse(payload, [&seen_keys](int depth, Json::parse_event_t event, Json& value) {
        if (depth > 16) {
            throw std::runtime_error("JSON nesting exceeds 16 levels");
        }
        if (event == Json::parse_event_t::object_start) {
            seen_keys.at(static_cast<std::size_t>(depth + 1)).clear();
        } else if (event == Json::parse_event_t::key &&
                   !seen_keys.at(static_cast<std::size_t>(depth))
                        .insert(value.get<std::string>())
                        .second) {
            throw std::runtime_error("duplicate JSON object key");
        }
        return true;
    });
}

void validate_message(const Json& message) {
    require(message.is_object(), "object required");
    require(message.contains("protocol_version") &&
                message["protocol_version"].is_number_integer() &&
                message["protocol_version"] == protocol_version,
            "unsupported version");
    require(message.contains("device_id") && message["device_id"].is_string() &&
                valid_device_id(message["device_id"].get<std::string>()),
            "device_id");
    require(message.contains("session_id") && message["session_id"].is_string() &&
                valid_device_id(message["session_id"].get<std::string>()),
            "session_id");
    require(message.contains("message_seq") && positive_integer(message["message_seq"]),
            "message_seq");
    require(message.contains("state") && message["state"].is_string() &&
                valid_state(message["state"].get<std::string>()),
            "state");
    require(message.contains("timestamp") && message["timestamp"].is_string() &&
                common::valid_utc_timestamp(message["timestamp"].get_ref<const std::string&>()),
            "UTC timestamp");
    require(message.contains("type") && message["type"].is_string(), "type");
    const auto type = message["type"].get<std::string>();
    constexpr std::array types{"hello",       "telemetry", "heartbeat", "state_transition",
                               "fault_event", "goodbye"};
    require(std::find(types.begin(), types.end(), type) != types.end(), "unknown type");
    if (type == "telemetry") {
        require(message.contains("sequence") && positive_integer(message["sequence"]),
                "sample sequence");
        require(message.contains("readings") && message["readings"].is_object(), "readings");
        const auto& readings = message["readings"];
        require(readings.size() == 5, "five readings required");
        for (const auto* key :
             {"temperature_c", "voltage_v", "current_a", "cpu_percent", "memory_percent"}) {
            require(readings.contains(key), "missing sensor field");
            const auto& value = readings[key];
            require(value.is_null() || (value.is_number() && std::isfinite(value.get<double>()) &&
                                        std::abs(value.get<double>()) <= 1.0e6),
                    "finite reading or null required");
        }
    }
    if (type == "state_transition") {
        require(message.contains("previous_state") && message["previous_state"].is_string() &&
                    valid_state(message["previous_state"].get<std::string>()),
                "previous_state");
        require(message.contains("event") && message["event"].is_string() &&
                    message["event"].get_ref<const std::string&>().size() <= 64,
                "event");
        require(message.contains("reason") && message["reason"].is_string() &&
                    message["reason"].get_ref<const std::string&>().size() <= 128,
                "reason");
    }
    if (type == "fault_event") {
        const std::array<Json, 5> sensor_names{"temperature_c", "voltage_v", "current_a",
                                               "cpu_percent", "memory_percent"};
        const std::array<Json, 3> severities{"none", "warning", "critical"};
        const std::array<Json, 3> actions{"activated", "cleared", "severity_changed"};
        require(message.contains("sensor") && std::find(sensor_names.begin(), sensor_names.end(),
                                                        message["sensor"]) != sensor_names.end(),
                "fault sensor");
        require(message.contains("severity") && std::find(severities.begin(), severities.end(),
                                                          message["severity"]) != severities.end(),
                "fault severity");
        require(message.contains("previous_severity") &&
                    std::find(severities.begin(), severities.end(), message["previous_severity"]) !=
                        severities.end(),
                "previous severity");
        require(message.contains("action") &&
                    std::find(actions.begin(), actions.end(), message["action"]) != actions.end(),
                "fault action");
        require(message.contains("sequence") && positive_integer(message["sequence"]),
                "fault sequence");
        require(
            message.contains("detected_at") && message["detected_at"].is_string() &&
                common::valid_utc_timestamp(message["detected_at"].get_ref<const std::string&>()),
            "fault detection timestamp");
    }
}

}  // namespace telemetry
