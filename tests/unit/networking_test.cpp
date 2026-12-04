#include <arpa/inet.h>
#include <gtest/gtest.h>
#include <sys/socket.h>

#include <atomic>
#include <chrono>
#include <future>
#include <string>
#include <thread>

#include "common/time.hpp"
#include "networking/client_config.hpp"
#include "networking/socket.hpp"
#include "telemetry/protocol.hpp"

namespace {
using namespace std::chrono_literals;
const std::atomic<bool> running{false};

std::pair<networking::Socket, networking::Socket> pair() {
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) {
        throw std::runtime_error("socketpair");
    }
    return {networking::Socket(fds[0]), networking::Socket(fds[1])};
}

TEST(FramingTest, ReceivesFragmentedAndCoalescedFrames) {
    auto [writer, reader] = pair();
    auto sending = std::async(std::launch::async, [&] {
        const auto length = htonl(5);
        std::string first(reinterpret_cast<const char*>(&length), 4);
        first += "hello";
        for (const char byte : first) {
            if (send(writer.get(), &byte, 1, MSG_NOSIGNAL) != 1) {
                throw std::runtime_error("send");
            }
            std::this_thread::sleep_for(1ms);
        }
        networking::write_frame(writer, "second", std::chrono::steady_clock::now() + 2s, running);
    });
    EXPECT_EQ(networking::read_frame(reader, std::chrono::steady_clock::now() + 2s, running),
              "hello");
    EXPECT_EQ(networking::read_frame(reader, std::chrono::steady_clock::now() + 2s, running),
              "second");
    sending.get();
}

TEST(FramingTest, HandlesShortWritesWithSmallSocketBuffer) {
    auto [writer, reader] = pair();
    int size = 1024;
    ASSERT_EQ(setsockopt(writer.get(), SOL_SOCKET, SO_SNDBUF, &size, sizeof(size)), 0);
    const std::string payload(networking::max_frame_bytes, 'x');
    auto sending = std::async(std::launch::async, [&] {
        networking::write_frame(writer, payload, std::chrono::steady_clock::now() + 3s, running);
    });
    EXPECT_EQ(networking::read_frame(reader, std::chrono::steady_clock::now() + 3s, running),
              payload);
    sending.get();
}

TEST(FramingTest, RejectsOversizedFrameBeforeAllocatingBody) {
    auto [writer, reader] = pair();
    auto size = htonl(networking::max_frame_bytes + 1);
    ASSERT_EQ(send(writer.get(), &size, 4, 0), 4);
    EXPECT_THROW(networking::read_frame(reader, std::chrono::steady_clock::now() + 1s, running),
                 std::runtime_error);
}

TEST(FramingTest, DetectsTruncationAndDeadline) {
    auto [writer, reader] = pair();
    auto size = htonl(100);
    ASSERT_EQ(send(writer.get(), &size, 4, 0), 4);
    EXPECT_THROW(networking::read_frame(reader, std::chrono::steady_clock::now() + 10ms, running),
                 std::runtime_error);
    writer = networking::Socket{};
    EXPECT_THROW(networking::read_frame(reader, std::chrono::steady_clock::now() + 1s, running),
                 std::runtime_error);
}

TEST(FramingTest, CancellationInterruptsWait) {
    auto [writer, reader] = pair();
    std::atomic<bool> stop{false};
    auto waiting = std::async(std::launch::async, [&] {
        EXPECT_THROW(networking::read_frame(reader, std::chrono::steady_clock::now() + 1min, stop),
                     std::runtime_error);
    });
    stop = true;
    EXPECT_EQ(waiting.wait_for(1s), std::future_status::ready);
    waiting.get();
}

TEST(ProtocolTest, ValidatesEnvelopeAndRejectsInvalidValues) {
    auto message = telemetry::envelope("heartbeat", "device-1", "session-1", 1, "NORMAL");
    EXPECT_NO_THROW(telemetry::validate_message(message));
    auto bad = message;
    bad["protocol_version"] = 2;
    EXPECT_THROW(telemetry::validate_message(bad), std::runtime_error);
    bad = message;
    bad["message_seq"] = -1;
    EXPECT_THROW(telemetry::validate_message(bad), std::runtime_error);
    bad = message;
    bad["device_id"] = "bad id";
    EXPECT_THROW(telemetry::validate_message(bad), std::runtime_error);
    bad = message;
    bad["timestamp"] = "now";
    EXPECT_THROW(telemetry::validate_message(bad), std::runtime_error);
    bad = message;
    bad["type"] = "telemetry";
    bad["sequence"] = 1;
    bad["readings"] = {{"temperature_c", 20}};
    EXPECT_THROW(telemetry::validate_message(bad), std::runtime_error);
}

TEST(ProtocolTest, RejectsDuplicateKeysAndExcessiveNesting) {
    EXPECT_THROW(telemetry::parse_message(R"({"type":"hello","type":"heartbeat"})"),
                 std::runtime_error);
    const std::string nested = std::string(30, '[') + "0" + std::string(30, ']');
    EXPECT_THROW(telemetry::parse_message(nested), std::runtime_error);
    EXPECT_NO_THROW(telemetry::parse_message(R"({"a":{"x":1},"b":{"x":2}})"));
}

TEST(ProtocolTest, ValidatesCalendarDatesAndUtcSyntax) {
    EXPECT_TRUE(common::valid_utc_timestamp("2024-02-29T23:59:59.999Z"));
    EXPECT_FALSE(common::valid_utc_timestamp("2026-02-29T23:59:59.999Z"));
    EXPECT_FALSE(common::valid_utc_timestamp("2026-13-01T00:00:00.000Z"));
    EXPECT_FALSE(common::valid_utc_timestamp("2026-04-31T00:00:00.000Z"));
    EXPECT_FALSE(common::valid_utc_timestamp("2026-01-01T24:00:00.000Z"));
    EXPECT_FALSE(common::valid_utc_timestamp("2026-01-01T00:00:00.000+00:00"));
}

TEST(NetworkConfigTest, RejectsUnresolvableNamesAndInvalidReconnectRanges) {
    auto value = telemetry::Json::parse(R"({
        "enabled":true,"host":"127.0.0.1","port":9000,"heartbeat_interval_ms":100,
        "connect_timeout_ms":500,"reconnect_min_ms":50,"reconnect_max_ms":1000})");
    EXPECT_NO_THROW(networking::parse_client_config(value));
    auto invalid = value;
    invalid["host"] = "example.invalid";
    EXPECT_THROW(networking::parse_client_config(invalid), std::runtime_error);
    invalid = value;
    invalid["host"] = "999.1.1.1";
    EXPECT_THROW(networking::parse_client_config(invalid), std::runtime_error);
    invalid = value;
    invalid["reconnect_min_ms"] = 1001;
    EXPECT_THROW(networking::parse_client_config(invalid), std::runtime_error);
}

TEST(FramingTest, RejectsEmptyWritesAndPreservesMovedSocketOwnership) {
    auto [writer, reader] = pair();
    const auto fd = writer.get();
    networking::Socket moved(std::move(writer));
    EXPECT_FALSE(writer);
    EXPECT_EQ(moved.get(), fd);
    EXPECT_THROW(networking::write_frame(moved, "", std::chrono::steady_clock::now() + 1s, running),
                 std::runtime_error);
}
}  // namespace
