#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace networking {

constexpr std::size_t max_frame_bytes = 65536;
using Deadline = std::chrono::steady_clock::time_point;

class Socket {
   public:
    explicit Socket(int fd = -1) noexcept : fd_(fd) {}
    ~Socket();
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    int get() const noexcept { return fd_; }
    explicit operator bool() const noexcept { return fd_ >= 0; }

   private:
    int fd_;
};

Socket listen_tcp(const std::string& address, std::uint16_t port, int backlog);
Socket accept_tcp(const Socket& listener);
Socket connect_tcp(const std::string& address, std::uint16_t port, Deadline deadline,
                   const std::atomic<bool>& stop);
std::uint16_t local_port(const Socket& socket);
bool wait_readable(const Socket& socket, std::chrono::milliseconds timeout);
void write_frame(const Socket& socket, const std::string& payload, Deadline deadline,
                 const std::atomic<bool>& stop);
std::string read_frame(const Socket& socket, Deadline deadline, const std::atomic<bool>& stop);

}  // namespace networking
