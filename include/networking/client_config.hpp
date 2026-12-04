#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <nlohmann/json_fwd.hpp>

namespace networking {

struct ClientConfig {
    bool enabled = false;
    std::string host = "127.0.0.1";
    std::uint16_t port = 9000;
    std::chrono::milliseconds heartbeat_interval{250};
    std::chrono::milliseconds connect_timeout{500};
    std::chrono::milliseconds reconnect_min{50};
    std::chrono::milliseconds reconnect_max{1000};
};

ClientConfig parse_client_config(const nlohmann::json& value);
}  // namespace networking
