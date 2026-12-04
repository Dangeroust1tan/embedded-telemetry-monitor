#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include "networking/client_config.hpp"
#include "telemetry/bounded_queue.hpp"
#include "telemetry/protocol.hpp"

namespace networking {

class Client {
   public:
    Client(ClientConfig config, std::string device_id);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    void publish(const telemetry::Json& record);
    void finish();
    void disconnect_for(std::chrono::milliseconds duration);

   private:
    void run();
    bool pause(std::chrono::milliseconds delay);

    ClientConfig config_;
    std::string id_;
    std::string session_;
    telemetry::BoundedQueue<telemetry::Json> outgoing_{64};
    std::atomic<bool> stop_{false};
    std::atomic<bool> finishing_{false};
    std::atomic<std::uint64_t> dropped_{0};
    std::atomic<std::int64_t> disconnected_until_{0};
    std::thread thread_;
};

}  // namespace networking
