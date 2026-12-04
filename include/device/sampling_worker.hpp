#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

#include "device/sensors.hpp"
#include "telemetry/bounded_queue.hpp"
#include "telemetry/sample.hpp"

namespace device {

class SamplingWorker {
   public:
    SamplingWorker(const Config& config, std::optional<std::uint64_t> sample_limit,
                   telemetry::BoundedQueue<telemetry::Sample>& output);
    SamplingWorker(std::unique_ptr<SensorSource> sensors, std::chrono::milliseconds interval,
                   std::optional<std::uint64_t> sample_limit,
                   telemetry::BoundedQueue<telemetry::Sample>& output);
    ~SamplingWorker();

    SamplingWorker(const SamplingWorker&) = delete;
    SamplingWorker& operator=(const SamplingWorker&) = delete;

    void request_stop();
    void finish();

   private:
    void run();

    std::unique_ptr<SensorSource> sensors_;
    std::chrono::milliseconds interval_;
    std::optional<std::uint64_t> sample_limit_;
    telemetry::BoundedQueue<telemetry::Sample>& output_;
    std::mutex stop_mutex_;
    std::condition_variable stop_changed_;
    bool stopping_ = false;
    std::exception_ptr failure_;
    std::thread thread_;
};

}  // namespace device
