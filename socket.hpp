#pragma once

#include "protocol.hpp"

#include <optional>
#include <string>

namespace mycord {

class Socket {
public:
    Socket(const std::string& host, const std::string& port);
    ~Socket();

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    void send_frame(const Frame& frame) const;
    std::optional<Frame> receive_frame() const;
    void shutdown() const noexcept;

private:
    int fd_;
};

} // namespace mycord
