#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "networking/socket.hpp"
#include "telemetry/protocol.hpp"

namespace monitoring {

struct Config {
    std::string bind_address;
    std::uint16_t port;
    std::chrono::milliseconds heartbeat_timeout;
    std::size_t max_clients;
    std::size_t max_devices;
};

Config load_config(const std::filesystem::path& path);
void serve(const Config& config, std::atomic<bool>& stop);

}  // namespace monitoring
