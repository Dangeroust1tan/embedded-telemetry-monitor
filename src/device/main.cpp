#include <atomic>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "device/config.hpp"
#include "device/sampling_worker.hpp"
#include "device/state_machine.hpp"
#include "telemetry/json_log.hpp"
#include "telemetry/protocol.hpp"
#ifdef TELEMETRY_POSIX
#include "networking/client.hpp"
#endif

namespace {

using namespace std::chrono_literals;

struct Options {
    std::filesystem::path config_path = "config/device.json";
    std::optional<std::uint64_t> sample_limit;
    std::optional<std::string> id;
    std::optional<std::string> host;
    std::optional<std::uint16_t> port;
    bool help = false;
};

std::atomic<bool> stop_requested{false};
static_assert(std::atomic<bool>::is_always_lock_free, "signal handler needs a lock-free flag");

void request_shutdown(int) {
    stop_requested.store(true, std::memory_order_relaxed);
}

Options parse_options(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option(argv[i]);
        if (option == "--help") {
            options.help = true;
            continue;
        }
        if (option != "--config" && option != "--samples" && option != "--device-id" &&
            option != "--host" && option != "--port") {
            throw std::runtime_error("unknown option " + std::string(option));
        }
        if (++i == argc) {
            throw std::runtime_error(std::string(option) + " requires a value");
        }
        if (option == "--config") {
            options.config_path = argv[i];
        } else if (option == "--device-id") {
            options.id = argv[i];
        } else if (option == "--host") {
            options.host = argv[i];
        } else {
            const std::string_view value(argv[i]);
            std::uint64_t limit = 0;
            const auto* end = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, limit);
            if (result.ec != std::errc{} || result.ptr != end || limit == 0) {
                throw std::runtime_error(std::string(option) + " must be a positive integer");
            }
            if (option == "--port") {
                if (limit > 65535) {
                    throw std::runtime_error("--port must be in [1, 65535]");
                }
                options.port = static_cast<std::uint16_t>(limit);
            } else {
                options.sample_limit = limit;
            }
        }
    }
    return options;
}

void run(const device::Config& config, std::optional<std::uint64_t> sample_limit) {
    if (std::signal(SIGINT, request_shutdown) == SIG_ERR ||
        std::signal(SIGTERM, request_shutdown) == SIG_ERR) {
        throw std::runtime_error("could not install shutdown signal handlers");
    }

#ifdef TELEMETRY_POSIX
    networking::Client client(config.network, config.device_id);
    telemetry::JsonLog log(std::cout, config.device_id, [&client](const auto& entry) {
        client.publish(entry);
    });
#else
    if (config.network.enabled) {
        throw std::runtime_error("network streaming requires a POSIX build");
    }
    telemetry::JsonLog log(std::cout, config.device_id);
#endif
    device::StateMachine machine;
    log.started();

    telemetry::BoundedQueue<telemetry::Sample> samples(32);
    device::SamplingWorker worker(config, sample_limit, samples);
    bool interrupted = false;
    while (!samples.drained()) {
        if (!interrupted && stop_requested.load(std::memory_order_relaxed)) {
            worker.request_stop();
            interrupted = true;
        }
        const auto sample = samples.pop_for(25ms);
        if (!sample) {
            continue;
        }
        const auto previous = machine.state();
        if (machine.apply(device::Event::valid_sample)) {
            log.transition(previous, machine.state(), device::Event::valid_sample,
                           "first_sample", sample->captured_at);
        }
        log.telemetry(*sample, machine.state());
    }

    worker.finish();
    const auto previous = machine.state();
    machine.apply(device::Event::shutdown);
    log.transition(previous, machine.state(), device::Event::shutdown,
                   interrupted ? "signal" : "sample_limit", std::chrono::system_clock::now());
#ifdef TELEMETRY_POSIX
    client.finish();
#endif
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        const auto options = parse_options(argc, argv);
        if (options.help) {
            std::cout << "Usage: device_simulator [--config PATH] [--samples N]\n"
                         "       [--device-id ID] [--host IPv4] [--port PORT]\n"
                         "Default config: config/device.json. Runs until interrupted if N is omitted.\n";
            return EXIT_SUCCESS;
        }
        auto config = device::load_config(options.config_path);
        if (options.id) {
            if (!telemetry::valid_device_id(*options.id)) {
                throw std::runtime_error("invalid --device-id");
            }
            config.device_id = *options.id;
        }
        if (options.host) {
            config.network.host = *options.host;
            config.network.enabled = true;
        }
        if (options.port) {
            config.network.port = *options.port;
            config.network.enabled = true;
        }
        run(config, options.sample_limit);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "device_simulator: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
