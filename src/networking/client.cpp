#include "networking/client.hpp"

#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <utility>

#include "networking/socket.hpp"

namespace networking {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
}  // namespace

Client::Client(ClientConfig config, std::string device_id)
    : config_(std::move(config)),
      id_(std::move(device_id)),
      session_(std::to_string(getpid()) + "-" +
               std::to_string(std::chrono::system_clock::now().time_since_epoch().count())) {
    if (config_.enabled) {
        thread_ = std::thread(&Client::run, this);
    }
}

Client::~Client() {
    stop_ = true;
    outgoing_.close();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void Client::publish(const telemetry::Json& record) {
    const auto type = record.at("type").get<std::string>();
    if (!config_.enabled ||
        (type != "telemetry" && type != "state_transition" && type != "fault_event")) {
        return;
    }
    if (!outgoing_.try_push(record)) {
        ++dropped_;
    }
}

void Client::disconnect_for(std::chrono::milliseconds duration) {
    disconnected_until_ = std::chrono::duration_cast<std::chrono::milliseconds>(
                              (Clock::now() + duration).time_since_epoch())
                              .count();
}

void Client::finish() {
    if (!thread_.joinable()) {
        return;
    }
    finishing_ = true;
    outgoing_.close();
    thread_.join();
    if (dropped_ > 0) {
        std::cerr << "network queue dropped " << dropped_ << " records\n";
    }
}

bool Client::pause(std::chrono::milliseconds delay) {
    const auto until = Clock::now() + delay;
    while (Clock::now() < until && !stop_ && !finishing_) {
        std::this_thread::sleep_for(std::min(
            10ms, std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now())));
    }
    return !stop_ && !finishing_;
}

void Client::run() {
    auto retry = config_.reconnect_min;
    std::string state = "INITIALIZING";
    while (!stop_) {
        const auto now =
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch())
                .count();
        if (now < disconnected_until_) {
            if (!pause(10ms)) {
                return;
            }
            continue;
        }
        try {
            auto socket = connect_tcp(config_.host, config_.port,
                                      Clock::now() + config_.connect_timeout, stop_);
            std::uint64_t message_sequence = 1;
            write_frame(
                socket,
                telemetry::envelope("hello", id_, session_, message_sequence++, state).dump(),
                Clock::now() + config_.connect_timeout, stop_);
            retry = config_.reconnect_min;
            auto last_sent = Clock::now();
            while (!stop_) {
                const auto current = std::chrono::duration_cast<std::chrono::milliseconds>(
                                         Clock::now().time_since_epoch())
                                         .count();
                if (current < disconnected_until_) {
                    throw std::runtime_error("injected network disconnection");
                }
                const auto record = outgoing_.pop_for(10ms);
                if (record) {
                    state = record->at("state").get<std::string>();
                    auto message = *record;
                    message["protocol_version"] = telemetry::protocol_version;
                    message["session_id"] = session_;
                    message["message_seq"] = message_sequence++;
                    write_frame(socket, message.dump(), Clock::now() + config_.connect_timeout,
                                stop_);
                    last_sent = Clock::now();
                }
                if (outgoing_.drained()) {
                    write_frame(
                        socket,
                        telemetry::envelope("goodbye", id_, session_, message_sequence++, state)
                            .dump(),
                        Clock::now() + config_.connect_timeout, stop_);
                    return;
                }
                if (Clock::now() - last_sent >= config_.heartbeat_interval) {
                    write_frame(
                        socket,
                        telemetry::envelope("heartbeat", id_, session_, message_sequence++, state)
                            .dump(),
                        Clock::now() + config_.connect_timeout, stop_);
                    last_sent = Clock::now();
                }
            }
        } catch (const std::exception& error) {
            if (!finishing_ && !stop_) {
                std::cerr << "network reconnect: " << error.what() << '\n';
            }
        }
        if (!pause(retry)) {
            return;
        }
        retry = std::min(retry * 2, config_.reconnect_max);
    }
}

}  // namespace networking
