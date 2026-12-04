#include <atomic>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string_view>

#include "monitoring/server.hpp"

namespace {
std::atomic<bool> stop{false};
static_assert(std::atomic<bool>::is_always_lock_free);
void shutdown_handler(int) { stop.store(true, std::memory_order_relaxed); }
}  // namespace

int main(int argc, char* argv[]) {
    try {
        std::filesystem::path config = "config/monitor.json";
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg(argv[i]);
            if (arg == "--help") {
                std::cout << "Usage: telemetry_monitor [--config PATH]\n";
                return EXIT_SUCCESS;
            }
            if (arg != "--config" || ++i == argc) {
                throw std::runtime_error("expected --config PATH");
            }
            config = argv[i];
        }
        if (std::signal(SIGINT, shutdown_handler) == SIG_ERR ||
            std::signal(SIGTERM, shutdown_handler) == SIG_ERR) {
            throw std::runtime_error("cannot install shutdown handlers");
        }
        monitoring::serve(monitoring::load_config(config), stop);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "telemetry_monitor: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
