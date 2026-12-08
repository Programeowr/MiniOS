#include "minios/interrupts.hpp"

#include <algorithm>

namespace minios {
namespace {
std::size_t index(InterruptType type) { return static_cast<std::size_t>(type); }
bool asynchronous(InterruptType type) { return index(type) <= index(InterruptType::Wake); }
}

const char* interrupt_name(InterruptType type) {
    constexpr const char* names[]{"TIMER", "DISK", "WAKE", "SOFTWARE", "SYSCALL", "PAGE FAULT",
                                  "ILLEGAL INSTRUCTION", "INVALID MEMORY"};
    return names[index(type)];
}

void InterruptController::on(InterruptType type, Handler handler) {
    handlers_.at(index(type)) = std::move(handler);
}
void InterruptController::mask(InterruptType type, bool masked) {
    if (!asynchronous(type)) throw std::invalid_argument("synchronous traps cannot be masked");
    masked_[index(type)] = masked;
}
void InterruptController::post(Tick due, Interrupt event) {
    if (!asynchronous(event.type)) throw std::invalid_argument("use trap for synchronous events");
    if ((event.type == InterruptType::Timer || event.coalesce) &&
        std::any_of(pending_.begin(), pending_.end(), [&](const auto& item) {
            const auto& other = item.second;
            return other.type == event.type && other.subject == event.subject &&
                   (other.coalesce || other.type == InterruptType::Timer);
        })) {
        return; // Periodic and swap-only interrupts can share a pending edge.
    }
    pending_.emplace(std::make_pair(due, sequence_++), event);
}
void InterruptController::deliver(Tick now) {
    for (auto it = pending_.begin(); it != pending_.end() && it->first.first <= now;) {
        if (masked_[index(it->second.type)]) { ++it; continue; }
        const auto event = it->second;
        it = pending_.erase(it);
        dispatch(event);
        // A handler can cancel other events. Restart from the next due event.
        it = pending_.begin();
    }
}
void InterruptController::trap(Interrupt event) {
    if (asynchronous(event.type)) throw std::invalid_argument("use post for asynchronous events");
    dispatch(event);
}
void InterruptController::dispatch(const Interrupt& event) {
    const auto saved_mode = cpu_.mode;
    cpu_.mode = Mode::Kernel;
    ++delivered_[index(event.type)];
    try {
        handlers_[index(event.type)](event);
    } catch (...) {
        cpu_.mode = saved_mode;
        throw;
    }
    cpu_.mode = saved_mode;
}
bool InterruptController::has_work() const {
    return std::any_of(pending_.begin(), pending_.end(), [this](const auto& item) {
        return item.second.type != InterruptType::Timer && !masked_[index(item.second.type)];
    });
}
void InterruptController::cancel(Word subject) {
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (it->second.subject == subject) it = pending_.erase(it);
        else ++it;
    }
}

} // namespace minios
