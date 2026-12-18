#include "protocol.hpp"

#include <arpa/inet.h>
#include <cstring>
#include <stdexcept>

namespace mycord {
namespace {

std::string read_string(const char* input, std::size_t width) {
    const auto* end = static_cast<const char*>(std::memchr(input, '\0', width));
    if (end == nullptr) {
        throw std::runtime_error("Received a frame with an unterminated string");
    }
    return std::string(input, end);
}

} // namespace

Frame encode(const Message& message) {
    if (message.username.size() >= username_size || message.text.size() >= message_size ||
        message.username.find('\0') != std::string::npos ||
        message.text.find('\0') != std::string::npos) {
        throw std::invalid_argument("Message fields do not fit the MyCord frame");
    }

    Frame frame{};
    frame.type = htonl(static_cast<std::uint32_t>(message.type));
    frame.timestamp = htonl(message.timestamp);
    std::memcpy(frame.username, message.username.data(), message.username.size());
    std::memcpy(frame.text, message.text.data(), message.text.size());
    return frame;
}

Message decode(const Frame& frame) {
    return {
        static_cast<MessageType>(ntohl(frame.type)),
        ntohl(frame.timestamp),
        read_string(frame.username, sizeof(frame.username)),
        read_string(frame.text, sizeof(frame.text)),
    };
}

} // namespace mycord
