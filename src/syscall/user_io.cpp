#include "minios/kernel.hpp"

#include <algorithm>
#include <ostream>

namespace minios {

std::string printable(std::string_view input) {
    std::string output;
    constexpr char hex[] = "0123456789abcdef";
    for (const auto ch : input) {
        const auto byte = static_cast<unsigned char>(ch);
        if ((byte >= 32 && byte <= 126) || ch == '\n' || ch == '\t') {
            output.push_back(ch);
        } else {
            output += "\\x";
            output += hex[byte / 16];
            output += hex[byte % 16];
        }
    }
    return output;
}

std::string Kernel::user_string(Thread& t, Word address, Word length) {
    if (length <= 0 || length > 256) throw std::invalid_argument("invalid string length");
    std::string text(static_cast<std::size_t>(length), '\0');
    bus(processes_.at(t.pid), t).read(address, reinterpret_cast<std::uint8_t*>(text.data()), text.size());
    return text;
}

Word Kernel::join_process(Thread& t, Word pid) {
    const auto it = processes_.find(pid);
    if (it == processes_.end() || it->second.parent != t.pid) return -10;
    auto& child = it->second;
    if (child.state == State::Terminated) {
        child.parent = 0;
        return child.status;
    }
    block(t, {Wait::Process, pid});
    return 0;
}

Word Kernel::console_read(Thread& t, Word address, std::size_t count, bool allow_block) {
    auto& p = processes_.at(t.pid);
    check_user_access(p, address, count, true);
    if (console_.empty()) {
        if (allow_block) block(t, {Wait::Console, 0, address, count});
        return 0;
    }
    const auto used = std::min(count, console_.size());
    bus(p, t).write(address, reinterpret_cast<const std::uint8_t*>(console_.data()), used);
    console_.erase(0, used);
    return static_cast<Word>(used);
}

void Kernel::feed_console(std::string_view input) {
    if (input.size() > max_transfer * 4 - console_.size()) throw LimitError("console input buffer full");
    console_.append(input);
    while (!console_.empty()) {
        auto* t = waiter(Wait::Console, 0);
        if (!t) break;
        Word result;
        try {
            result = console_read(*t, t->wait.address, t->wait.size, false);
        } catch (const MemoryError&) {
            result = -14;
        } catch (const LimitError&) {
            result = -12;
        }
        wake(*t, result);
    }
}

Word Kernel::console_write(Thread& t, Word address, std::size_t count) {
    std::string text(count, '\0');
    bus(processes_.at(t.pid), t).read(address, reinterpret_cast<std::uint8_t*>(text.data()), count);
    const auto result = emit_console(printable(text));
    return result < 0 ? result : static_cast<Word>(count);
}

Word Kernel::emit_console(std::string_view text) {
    if (text.size() > max_console_output - console_output_) return -28;
    console_output_ += text.size();
    if (output_) *output_ << text;
    return 0;
}

} // namespace minios
