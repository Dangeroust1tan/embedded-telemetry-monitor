#include "monitoring/server.hpp"

#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>

#include "common/settings.hpp"
#include "common/time.hpp"

namespace monitoring {
namespace {

using telemetry::Json;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

class Registry {
   public:
    explicit Registry(std::size_t capacity) : capacity_(capacity) {}

    void claim(const std::string& id) {
        std::lock_guard lock(mutex_);
        const auto found = devices_.find(id);
        if (found != devices_.end() && found->second.connected) {
            throw std::runtime_error("device ID already connected");
        }
        if (found == devices_.end() && devices_.size() == capacity_) {
            throw std::runtime_error("device registry capacity reached");
        }
        devices_[id].connected = true;
    }

    void update(const std::string& id, const Json& message) {
        std::lock_guard lock(mutex_);
        auto& entry = devices_.at(id);
        entry.state = message.at("state").get<std::string>();
        if (message.at("type") == "telemetry") {
            entry.latest = message;
        }
    }

    void release(const std::string& id) {
        std::lock_guard lock(mutex_);
        devices_.at(id).connected = false;
    }

   private:
    struct Device {
        bool connected = false;
        std::string state = "INITIALIZING";
        Json latest;
    };
    std::size_t capacity_;
    std::mutex mutex_;
    std::map<std::string, Device> devices_;
};

class Output {
   public:
    void record(Json message) {
        std::lock_guard lock(mutex_);
        message["received_at"] = common::utc_timestamp();
        std::cout << message.dump(-1, ' ', false, Json::error_handler_t::replace) << '\n'
                  << std::flush;
        if (!std::cout) {
            failed_ = true;
            throw std::runtime_error("monitor log write failed");
        }
        if (message.value("type", "") == "state_transition") {
            std::cerr << message.at("device_id").get<std::string>() << " state "
                      << message.at("previous_state").get<std::string>() << " -> "
                      << message.at("state").get<std::string>() << '\n';
        }
    }

    void event(const std::string& id, const std::string& status, const std::string& reason) {
        record({{"type", "connectivity"},
                {"device_id", id},
                {"connectivity", status},
                {"reason", reason},
                {"timestamp", common::utc_timestamp()}});
        std::lock_guard lock(mutex_);
        std::cerr << id << " " << status << " (" << reason << ")\n";
    }

    bool failed() const noexcept { return failed_.load(); }
    void mark_failed() noexcept { failed_ = true; }

   private:
    std::mutex mutex_;
    std::atomic<bool> failed_{false};
};

void connection(networking::Socket socket, const Config& config, Registry& registry, Output& output,
                std::atomic<bool>& stop) {
    std::string id;
    std::string session;
    std::string reason = "unexpected_disconnect";
    bool claimed = false;
    try {
        std::uint64_t last_message = 0;
        std::uint64_t last_sample = 0;
        while (!stop) {
            const auto payload =
                networking::read_frame(socket, Clock::now() + config.heartbeat_timeout, stop);
            auto message = telemetry::parse_message(payload);
            telemetry::validate_message(message);
            const auto type = message.at("type").get<std::string>();
            if (!claimed) {
                if (type != "hello" || message.at("message_seq") != 1) {
                    throw std::runtime_error("connection must begin with hello sequence 1");
                }
                id = message.at("device_id").get<std::string>();
                session = message.at("session_id").get<std::string>();
                registry.claim(id);
                claimed = true;
                output.event(id, "CONNECTED", "hello");
            } else if (type == "hello" || message.at("device_id") != id ||
                       message.at("session_id") != session) {
                throw std::runtime_error("connection identity changed");
            }
            const auto sequence = message.at("message_seq").get<std::uint64_t>();
            if (sequence != last_message + 1) {
                throw std::runtime_error("nonconsecutive message sequence");
            }
            last_message = sequence;
            if (type == "telemetry") {
                const auto sample = message.at("sequence").get<std::uint64_t>();
                if (sample <= last_sample) {
                    throw std::runtime_error("nonincreasing sample sequence");
                }
                last_sample = sample;
            }
            registry.update(id, message);
            output.record(message);
            if (type == "goodbye") {
                reason = "graceful";
                break;
            }
        }
        if (stop) {
            reason = "server_shutdown";
        }
    } catch (const std::exception& error) {
        const std::string detail = error.what();
        if (stop) {
            reason = "server_shutdown";
        } else if (detail == "socket timeout") {
            reason = "heartbeat_timeout";
        } else if (detail != "peer closed connection") {
            reason = "protocol_or_io_error";
        }
        try {
            output.record({{"type", "connection_error"},
                           {"device_id", id},
                           {"timestamp", common::utc_timestamp()},
                           {"detail", detail}});
        } catch (...) {
            stop = true;
        }
    }
    if (claimed) {
        registry.release(id);
        try {
            output.event(id, "DISCONNECTED", reason);
        } catch (...) {
            stop = true;
        }
    }
}

struct Worker {
    std::thread thread;
    std::shared_ptr<std::atomic<bool>> done;
};

class Workers {
   public:
    ~Workers() { join(); }

    void join() {
        for (auto& worker : workers) {
            if (worker.thread.joinable()) {
                worker.thread.join();
            }
        }
    }

    void reap() {
        for (auto it = workers.begin(); it != workers.end();) {
            if (*it->done) {
                it->thread.join();
                it = workers.erase(it);
            } else {
                ++it;
            }
        }
    }
    std::vector<Worker> workers;
};

}  // namespace

Config load_config(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open monitor config " + path.string());
    }
    const auto root = Json::parse(input);
    common::keys(root,
                 {"bind_address", "port", "heartbeat_timeout_ms", "max_clients", "max_devices"},
                 "monitor");
    const auto address = common::text(root, "bind_address", 64);
    common::require_ipv4(address);
    return {
        address,
        static_cast<std::uint16_t>(common::integer(root, "port", 0, 65535)),
        std::chrono::milliseconds(common::integer(root, "heartbeat_timeout_ms", 50, 60000)),
        static_cast<std::size_t>(common::integer(root, "max_clients", 1, 256)),
        static_cast<std::size_t>(common::integer(root, "max_devices", 1, 4096)),
    };
}

void serve(const Config& config, std::atomic<bool>& stop) {
    Registry registry(config.max_devices);
    Output output;
    Workers workers;
    auto listener = networking::listen_tcp(config.bind_address, config.port,
                                           static_cast<int>(config.max_clients));
    output.record({{"type", "server_ready"},
                   {"port", networking::local_port(listener)},
                   {"timestamp", common::utc_timestamp()}});
    try {
        while (!stop) {
            workers.reap();
            if (!networking::wait_readable(listener, 50ms)) {
                continue;
            }
            auto socket = networking::accept_tcp(listener);
            if (!socket) {
                continue;
            }
            if (workers.workers.size() == config.max_clients) {
                output.record({{"type", "connection_rejected"},
                               {"reason", "max_clients"},
                               {"timestamp", common::utc_timestamp()}});
                continue;
            }
            auto done = std::make_shared<std::atomic<bool>>(false);
            workers.workers.emplace_back();
            auto& worker = workers.workers.back();
            worker.done = done;
            worker.thread = std::thread(
                [socket = std::move(socket), &config, &registry, &output, &stop, done]() mutable {
                    try {
                        connection(std::move(socket), config, registry, output, stop);
                    } catch (...) {
                        output.mark_failed();
                        stop = true;
                    }
                    *done = true;
                });
        }
    } catch (...) {
        stop = true;
        throw;
    }
    workers.join();
    if (output.failed()) {
        throw std::runtime_error("monitor worker or diagnostic failure");
    }
}

}  // namespace monitoring
