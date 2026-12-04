#include "networking/socket.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace networking {
namespace {

[[noreturn]] void fail(const char* operation) {
    throw std::runtime_error(std::string(operation) + ": " + std::strerror(errno));
}

sockaddr_in endpoint(const std::string& address, std::uint16_t port) {
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_port = htons(port);
    const auto ip = address == "localhost" ? "127.0.0.1" : address;
    if (inet_pton(AF_INET, ip.c_str(), &result.sin_addr) != 1) {
        throw std::runtime_error("address must be an IPv4 literal or localhost");
    }
    return result;
}

void ready(int fd, short events, Deadline deadline, const std::atomic<bool>& stop) {
    while (!stop.load(std::memory_order_relaxed)) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   deadline - std::chrono::steady_clock::now())
                                   .count();
        if (remaining <= 0) {
            throw std::runtime_error("socket timeout");
        }
        pollfd descriptor{fd, events, 0};
        const int result =
            poll(&descriptor, 1, static_cast<int>(std::min<std::int64_t>(remaining, 50)));
        if (result < 0 && errno != EINTR) {
            fail("poll");
        }
        if (result > 0) {
            if (descriptor.revents & POLLNVAL) {
                throw std::runtime_error("invalid socket");
            }
            return;
        }
    }
    throw std::runtime_error("socket operation cancelled");
}

void read_exact(int fd, void* buffer, std::size_t size, Deadline deadline,
                const std::atomic<bool>& stop) {
    auto* bytes = static_cast<char*>(buffer);
    std::size_t offset = 0;
    while (offset < size) {
        ready(fd, POLLIN, deadline, stop);
        const auto received = recv(fd, bytes + offset, size - offset, MSG_DONTWAIT);
        if (received == 0) {
            throw std::runtime_error("peer closed connection");
        }
        if (received < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            fail("recv");
        }
        offset += static_cast<std::size_t>(received);
    }
}

}  // namespace

Socket::~Socket() {
    if (fd_ >= 0) {
        close(fd_);
    }
}

Socket::Socket(Socket&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}

Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) {
        if (fd_ >= 0) {
            close(fd_);
        }
        fd_ = std::exchange(other.fd_, -1);
    }
    return *this;
}

Socket listen_tcp(const std::string& address, std::uint16_t port, int backlog) {
    Socket socket(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    if (!socket) {
        fail("socket");
    }
    int reuse = 1;
    if (setsockopt(socket.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        fail("setsockopt");
    }
    const auto target = endpoint(address, port);
    if (bind(socket.get(), reinterpret_cast<const sockaddr*>(&target), sizeof(target)) < 0) {
        fail("bind");
    }
    if (listen(socket.get(), backlog) < 0) {
        fail("listen");
    }
    return socket;
}

Socket accept_tcp(const Socket& listener) {
    const int fd = accept4(listener.get(), nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (fd < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
        fail("accept");
    }
    return Socket(fd);
}

Socket connect_tcp(const std::string& address, std::uint16_t port, Deadline deadline,
                   const std::atomic<bool>& stop) {
    Socket socket(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    if (!socket) {
        fail("socket");
    }
    const auto target = endpoint(address, port);
    const int result =
        connect(socket.get(), reinterpret_cast<const sockaddr*>(&target), sizeof(target));
    if (result < 0 && errno != EINPROGRESS) {
        fail("connect");
    }
    if (result < 0) {
        ready(socket.get(), POLLOUT, deadline, stop);
        int error = 0;
        socklen_t length = sizeof(error);
        if (getsockopt(socket.get(), SOL_SOCKET, SO_ERROR, &error, &length) < 0) {
            fail("getsockopt");
        }
        if (error) {
            throw std::runtime_error(std::string("connect: ") + std::strerror(error));
        }
    }
    return socket;
}

std::uint16_t local_port(const Socket& socket) {
    sockaddr_in address{};
    socklen_t length = sizeof(address);
    if (getsockname(socket.get(), reinterpret_cast<sockaddr*>(&address), &length) < 0) {
        fail("getsockname");
    }
    return ntohs(address.sin_port);
}

bool wait_readable(const Socket& socket, std::chrono::milliseconds timeout) {
    pollfd descriptor{socket.get(), POLLIN, 0};
    const int result = poll(&descriptor, 1, static_cast<int>(timeout.count()));
    if (result < 0 && errno != EINTR) {
        fail("poll");
    }
    return result > 0;
}

void write_frame(const Socket& socket, const std::string& payload, Deadline deadline,
                 const std::atomic<bool>& stop) {
    if (payload.empty() || payload.size() > max_frame_bytes) {
        throw std::runtime_error("invalid frame length");
    }
    const auto length = htonl(static_cast<std::uint32_t>(payload.size()));
    std::string frame(reinterpret_cast<const char*>(&length), sizeof(length));
    frame += payload;
    std::size_t offset = 0;
    while (offset < frame.size()) {
        ready(socket.get(), POLLOUT, deadline, stop);
        const auto sent = send(socket.get(), frame.data() + offset, frame.size() - offset,
                               MSG_NOSIGNAL | MSG_DONTWAIT);
        if (sent < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            fail("send");
        }
        if (sent == 0) {
            throw std::runtime_error("send made no progress");
        }
        offset += static_cast<std::size_t>(sent);
    }
}

std::string read_frame(const Socket& socket, Deadline deadline, const std::atomic<bool>& stop) {
    std::uint32_t network_length = 0;
    read_exact(socket.get(), &network_length, sizeof(network_length), deadline, stop);
    const auto size = ntohl(network_length);
    if (size == 0 || size > max_frame_bytes) {
        throw std::runtime_error("invalid frame length");
    }
    std::string payload(size, '\0');
    read_exact(socket.get(), payload.data(), payload.size(), deadline, stop);
    return payload;
}

}  // namespace networking
