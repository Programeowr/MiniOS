#pragma once
#include "minios/machine.hpp"

#include <deque>

namespace minios {

constexpr std::size_t max_channels = 32;
constexpr std::size_t pipe_capacity = 256;
constexpr std::size_t queue_capacity = 8;
constexpr std::size_t message_capacity = 128;

struct Pipe {
    std::deque<std::uint8_t> bytes;
    std::size_t readers = 0, writers = 0;
};
struct MessageQueue {
    std::deque<Bytes> messages;
    std::size_t members = 0;
};

} // namespace minios
