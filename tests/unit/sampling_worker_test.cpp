#include <chrono>
#include <memory>
#include <stdexcept>

#include <gtest/gtest.h>

#include "device/sampling_worker.hpp"

namespace {
using namespace std::chrono_literals;

class BrokenSensor final : public device::SensorSource {
public:
    telemetry::Readings sample() override { throw std::runtime_error("sensor unavailable"); }
};

TEST(SamplingWorkerTest, PropagatesSensorFailureAndClosesQueue) {
    telemetry::BoundedQueue<telemetry::Sample> queue(1);
    device::SamplingWorker worker(std::make_unique<BrokenSensor>(), 1ms, 1, queue);
    EXPECT_THROW(worker.finish(), std::runtime_error);
    EXPECT_TRUE(queue.drained());
}

TEST(SamplingWorkerTest, StopInterruptsLongSamplingWait) {
    device::Config config{"test", 60s, 42, {{20, 30, 40, 1}, {4, 5, 6, 0.1},
                                         {0, 1, 2, 0.1}, {0, 25, 100, 1}, {0, 50, 100, 1}}};
    telemetry::BoundedQueue<telemetry::Sample> queue(1);
    device::SamplingWorker worker(config, std::nullopt, queue);
    ASSERT_TRUE(queue.pop_for(2s));
    worker.request_stop();
    worker.finish();
    EXPECT_TRUE(queue.drained());
}
}  // namespace
