#include "socket.hpp"

#include <cerrno>
#include <memory>
#include <netdb.h>
#include <stdexcept>
#include <sys/socket.h>
#include <system_error>
#include <unistd.h>

namespace mycord {

Socket::Socket(const std::string& host, const std::string& port) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* addresses = nullptr;
    const int result = getaddrinfo(host.c_str(), port.c_str(), &hints, &addresses);
    if (result != 0) {
        throw std::runtime_error(std::string("DNS/Address resolution failed: ") + gai_strerror(result));
    }
    const std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> resolved(addresses, freeaddrinfo);

    const int fd = ::socket(resolved->ai_family, resolved->ai_socktype, resolved->ai_protocol);
    if (fd == -1) {
        throw std::runtime_error("Failed to create socket");
    }
    if (connect(fd, resolved->ai_addr, resolved->ai_addrlen) == -1) {
        close(fd);
        throw std::runtime_error("Failed to connect to server");
    }
    fd_ = fd;
}

Socket::~Socket() {
    close(fd_);
}

void Socket::send_frame(const Frame& frame) const {
    const auto* bytes = reinterpret_cast<const char*>(&frame);
    std::size_t sent = 0;
    while (sent < sizeof(frame)) {
        const auto count = send(fd_, bytes + sent, sizeof(frame) - sent, 0);
        if (count <= 0) {
            throw std::system_error(count == 0 ? EPIPE : errno, std::generic_category(), "Send");
        }
        sent += static_cast<std::size_t>(count);
    }
}

std::optional<Frame> Socket::receive_frame() const {
    Frame frame{};
    auto* bytes = reinterpret_cast<char*>(&frame);
    std::size_t received = 0;
    while (received < sizeof(frame)) {
        const auto count = recv(fd_, bytes + received, sizeof(frame) - received, 0);
        if (count == -1) {
            if (errno == EINTR) {
                continue;
            }
            throw std::system_error(errno, std::generic_category(), "Receive");
        }
        if (count == 0) {
            if (received == 0) {
                return std::nullopt;
            }
            throw std::runtime_error("Connection closed mid-frame");
        }
        received += static_cast<std::size_t>(count);
    }
    return frame;
}

void Socket::shutdown() const noexcept {
    ::shutdown(fd_, SHUT_RDWR);
}

} // namespace mycord
