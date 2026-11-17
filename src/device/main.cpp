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

namespace {

using namespace std::chrono_literals;

struct Options {
    std::filesystem::path config_path = "config/device.json";
    std::optional<std::uint64_t> sample_limit;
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
        if (option != "--config" && option != "--samples") {
            throw std::runtime_error("unknown option " + std::string(option));
        }
        if (++i == argc) {
            throw std::runtime_error(std::string(option) + " requires a value");
        }
        if (option == "--config") {
            options.config_path = argv[i];
        } else {
            const std::string_view value(argv[i]);
            std::uint64_t limit = 0;
            const auto* end = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, limit);
            if (result.ec != std::errc{} || result.ptr != end || limit == 0) {
                throw std::runtime_error("--samples must be a positive integer");
            }
            options.sample_limit = limit;
        }
    }
    return options;
}

void run(const device::Config& config, std::optional<std::uint64_t> sample_limit) {
    if (std::signal(SIGINT, request_shutdown) == SIG_ERR ||
        std::signal(SIGTERM, request_shutdown) == SIG_ERR) {
        throw std::runtime_error("could not install shutdown signal handlers");
    }

    telemetry::JsonLog log(std::cout, config.device_id);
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
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        const auto options = parse_options(argc, argv);
        if (options.help) {
            std::cout << "Usage: device_simulator [--config PATH] [--samples N]\n"
                         "Default config: config/device.json. Runs until interrupted if N is omitted.\n";
            return EXIT_SUCCESS;
        }
        run(device::load_config(options.config_path), options.sample_limit);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "device_simulator: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
