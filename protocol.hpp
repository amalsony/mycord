#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace mycord {

constexpr std::size_t username_size = 32;
constexpr std::size_t message_size = 1024;
constexpr std::size_t frame_size = 8 + username_size + message_size;

enum class MessageType : std::uint32_t {
    login = 0,
    logout = 1,
    send = 2,
    received = 10,
    disconnect = 12,
    system = 13,
};

struct Message {
    MessageType type;
    std::uint32_t timestamp;
    std::string username;
    std::string text;
};

// The integer fields use network byte order.
struct [[gnu::packed]] Frame {
    std::uint32_t type;
    std::uint32_t timestamp;
    char username[username_size];
    char text[message_size];
};

static_assert(sizeof(Frame) == frame_size);
static_assert(offsetof(Frame, timestamp) == 4);
static_assert(offsetof(Frame, username) == 8);
static_assert(offsetof(Frame, text) == 8 + username_size);

Frame encode(const Message& message);
Message decode(const Frame& frame);

} // namespace mycord
