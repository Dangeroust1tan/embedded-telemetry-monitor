#include "telemetry/bounded_queue.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <future>

namespace {

using namespace std::chrono_literals;
using telemetry::BoundedQueue;

TEST(BoundedQueueTest, RejectsZeroCapacity) {
    EXPECT_THROW(BoundedQueue<int>(0), std::invalid_argument);
}

TEST(BoundedQueueTest, NonblockingPushRejectsFullAndClosedQueues) {
    BoundedQueue<int> queue(1);
    EXPECT_TRUE(queue.try_push(1));
    EXPECT_FALSE(queue.try_push(2));
    EXPECT_EQ(queue.pop_for(0ms), 1);
    EXPECT_TRUE(queue.try_push(2));
    queue.close();
    EXPECT_FALSE(queue.try_push(3));
    EXPECT_EQ(queue.pop_for(0ms), 2);
}

TEST(BoundedQueueTest, DrainsInOrderAfterClose) {
    BoundedQueue<int> queue(2);
    EXPECT_TRUE(queue.push(10));
    EXPECT_TRUE(queue.push(20));
    queue.close();
    queue.close();
    EXPECT_FALSE(queue.push(30));
    EXPECT_FALSE(queue.drained());
    EXPECT_EQ(queue.pop_for(0ms), 10);
    EXPECT_EQ(queue.pop_for(0ms), 20);
    EXPECT_TRUE(queue.drained());
    EXPECT_EQ(queue.pop_for(0ms), std::nullopt);
}

TEST(BoundedQueueTest, PushWaitsForSpace) {
    BoundedQueue<int> queue(1);
    EXPECT_TRUE(queue.push(10));
    auto producer = std::async(std::launch::async, [&] { return queue.push(20); });
    EXPECT_EQ(producer.wait_for(20ms), std::future_status::timeout);
    EXPECT_EQ(queue.pop_for(0ms), 10);
    EXPECT_TRUE(producer.get());
    EXPECT_EQ(queue.pop_for(0ms), 20);
}

TEST(BoundedQueueTest, CloseReleasesProducer) {
    BoundedQueue<int> queue(1);
    EXPECT_TRUE(queue.push(10));
    auto producer = std::async(std::launch::async, [&] { return queue.push(20); });
    EXPECT_EQ(producer.wait_for(20ms), std::future_status::timeout);
    queue.close();
    EXPECT_FALSE(producer.get());
    EXPECT_EQ(queue.pop_for(0ms), 10);
}

TEST(BoundedQueueTest, CloseReleasesConsumer) {
    BoundedQueue<int> queue(1);
    auto consumer = std::async(std::launch::async, [&] { return queue.pop_for(5s); });
    EXPECT_EQ(consumer.wait_for(20ms), std::future_status::timeout);
    queue.close();
    EXPECT_EQ(consumer.wait_for(2s), std::future_status::ready);
    EXPECT_EQ(consumer.get(), std::nullopt);
}

TEST(BoundedQueueTest, TimeoutLeavesQueueOpen) {
    BoundedQueue<int> queue(1);
    EXPECT_EQ(queue.pop_for(5ms), std::nullopt);
    EXPECT_FALSE(queue.drained());
    EXPECT_TRUE(queue.push(42));
    EXPECT_EQ(queue.pop_for(0ms), 42);
}

}  // namespace
