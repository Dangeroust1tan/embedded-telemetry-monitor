#include "device/sampling_worker.hpp"

namespace device {

SamplingWorker::SamplingWorker(const Config& config, std::optional<std::uint64_t> sample_limit,
                               telemetry::BoundedQueue<telemetry::Sample>& output)
    : sensors_(config),
      interval_(config.sample_interval),
      sample_limit_(sample_limit),
      output_(output),
      thread_(&SamplingWorker::run, this) {}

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
                                           sensors_.sample()};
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
