#include "device/sampling_worker.hpp"

#include <stdexcept>
#include <utility>

namespace device {

SamplingWorker::SamplingWorker(const Config& config, std::optional<std::uint64_t> sample_limit,
                               telemetry::BoundedQueue<telemetry::Sample>& output)
    : SamplingWorker(std::make_unique<SensorSimulator>(config), config.sample_interval,
                     sample_limit, output) {}

SamplingWorker::SamplingWorker(std::unique_ptr<SensorSource> sensors,
                               std::chrono::milliseconds interval,
                               std::optional<std::uint64_t> sample_limit,
                               telemetry::BoundedQueue<telemetry::Sample>& output)
    : sensors_(std::move(sensors)),
      interval_(interval),
      sample_limit_(sample_limit),
      output_(output) {
    if (!sensors_ || interval_.count() <= 0 || (sample_limit_ && *sample_limit_ == 0)) {
        throw std::invalid_argument(
            "sampling requires a source, positive interval and sample limit");
    }
    thread_ = std::thread(&SamplingWorker::run, this);
}

SamplingWorker::~SamplingWorker() {
    if (thread_.joinable()) {
        request_stop();
        thread_.join();
    }
}

void SamplingWorker::request_stop() {
    {
        std::lock_guard lock(stop_mutex_);
        stopping_ = true;
    }
    output_.close();
    stop_changed_.notify_all();
}

void SamplingWorker::finish() {
    thread_.join();
    if (failure_) {
        std::rethrow_exception(failure_);
    }
}

void SamplingWorker::run() {
    try {
        for (std::uint64_t sequence = 1;; ++sequence) {
            const auto next_sample = std::chrono::steady_clock::now() + interval_;
            const telemetry::Sample sample{sequence, std::chrono::system_clock::now(),
                                           sensors_->sample()};
            if (!output_.push(sample) || (sample_limit_ && sequence == *sample_limit_)) {
                break;
            }

            std::unique_lock lock(stop_mutex_);
            if (stop_changed_.wait_until(lock, next_sample, [this] { return stopping_; })) {
                break;
            }
        }
    } catch (...) {
        failure_ = std::current_exception();
    }
    output_.close();
}

}  // namespace device
