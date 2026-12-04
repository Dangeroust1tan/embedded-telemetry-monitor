#include "networking/client_config.hpp"

#include "common/settings.hpp"

namespace networking {

ClientConfig parse_client_config(const nlohmann::json& value) {
    common::keys(value,
                 {"enabled", "host", "port", "heartbeat_interval_ms", "connect_timeout_ms",
                  "reconnect_min_ms", "reconnect_max_ms"},
                 "network");
    ClientConfig config;
    if (!value.at("enabled").is_boolean()) {
        throw std::runtime_error("network.enabled requires a boolean");
    }
    config.enabled = value.at("enabled").get<bool>();
    config.host = common::text(value, "host", 64);
    common::require_ipv4(config.host);
    config.port = static_cast<std::uint16_t>(common::integer(value, "port", 1, 65535));
    config.heartbeat_interval =
        std::chrono::milliseconds(common::integer(value, "heartbeat_interval_ms", 10, 60000));
    config.connect_timeout =
        std::chrono::milliseconds(common::integer(value, "connect_timeout_ms", 10, 10000));
    config.reconnect_min =
        std::chrono::milliseconds(common::integer(value, "reconnect_min_ms", 10, 60000));
    config.reconnect_max =
        std::chrono::milliseconds(common::integer(value, "reconnect_max_ms", 10, 60000));
    if (config.reconnect_min > config.reconnect_max) {
        throw std::runtime_error("reconnect_min_ms must be <= reconnect_max_ms");
    }
    return config;
}
}  // namespace networking
