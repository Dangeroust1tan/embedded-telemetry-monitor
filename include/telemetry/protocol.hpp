#pragma once
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace telemetry {
using Json = nlohmann::json;
constexpr int protocol_version = 1;

bool valid_device_id(const std::string& id);
bool valid_state(const std::string& state);
void validate_message(const Json& message);
Json parse_message(std::string_view payload);
Json envelope(const std::string& type, const std::string& id, const std::string& session,
              std::uint64_t message_sequence, const std::string& state);
}  // namespace telemetry
