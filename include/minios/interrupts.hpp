#pragma once
#include "minios/machine.hpp"

#include <map>
#include <utility>

namespace minios {

enum class InterruptType { Timer, Disk, Wake, Software, Syscall, PageFault, Illegal, InvalidMemory, Count };
struct Interrupt {
    InterruptType type;
    Word subject = 0;
    Word value = 0;
    bool coalesce = false;
};
constexpr auto interrupt_count = static_cast<std::size_t>(InterruptType::Count);
const char* interrupt_name(InterruptType type);

class InterruptController {
public:
    using Handler = std::function<void(const Interrupt&)>;
    explicit InterruptController(Cpu& cpu) : cpu_(cpu) {}
    void on(InterruptType type, Handler handler);
    void mask(InterruptType type, bool masked);
    bool masked(InterruptType type) const { return masked_.at(static_cast<std::size_t>(type)); }
    void post(Tick due, Interrupt event);
    void deliver(Tick now);
    void trap(Interrupt event);
    bool has_work() const;
    void clear() { pending_.clear(); }
    void cancel(Word subject);
    std::size_t pending() const { return pending_.size(); }
    const auto& delivered() const { return delivered_; }
private:
    void dispatch(const Interrupt& event);
    Cpu& cpu_;
    std::array<Handler, interrupt_count> handlers_{};
    std::array<bool, interrupt_count> masked_{};
    std::array<Tick, interrupt_count> delivered_{};
    std::map<std::pair<Tick, Tick>, Interrupt> pending_;
    Tick sequence_ = 0;
};

} // namespace minios
