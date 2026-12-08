#include "minios/kernel.hpp"

#include <algorithm>
#include <limits>

namespace minios {

Word Kernel::create_thread(Process& p, Word entry, Word argument) {
    if (entry < 0 || static_cast<std::size_t>(entry) >= p.program->code.size()) return -22;
    if (next_tid_ == std::numeric_limits<Word>::max()) return -11;
    if (p.threads.size() >= config_.threads) {
        const auto old = std::find_if(p.threads.begin(), p.threads.end(), [this](Word id) {
            return threads_.at(id).joined;
        });
        if (old == p.threads.end()) return -11;
        threads_.erase(*old);
        p.threads.erase(old);
    }
    std::size_t slot = 0;
    while (std::any_of(p.threads.begin(), p.threads.end(), [this, slot](Word id) {
        const auto& t = threads_.at(id);
        return t.slot == slot && t.state != State::Terminated;
    })) {
        ++slot;
    }
    Thread t;
    t.id = next_tid_++;
    t.pid = p.id;
    t.slot = slot;
    t.stack_bottom = config_.address(config_.stack_page(slot));
    t.stack_top = t.stack_bottom + config_.address(config_.stack_pages);
    t.context.sp = t.stack_top;
    t.context.pc = static_cast<std::size_t>(entry);
    t.context.registers[1] = argument;
    memory_.allocate(p.space, config_.stack_page(slot), config_.stack_pages);
    const auto id = t.id;
    p.threads.push_back(id);
    threads_.emplace(id, std::move(t));
    ready(threads_.at(id));
    log("created PID " + std::to_string(p.id) + " TID " + std::to_string(id));
    return id;
}

void Kernel::block(Thread& t, Block wait) {
    if (t.id != current_ || t.state != State::Running) throw std::logic_error("only current thread can block");
    wait.order = ++wait_order_;
    t.wait = std::move(wait);
    transition(t.state, State::Blocked);
    current_ = 0;
    update_process(processes_.at(t.pid));
    log("blocked TID " + std::to_string(t.id));
}

void Kernel::wake(Thread& t, Word result) {
    if (t.state != State::Blocked) throw std::logic_error("wake requires a blocked thread");
    t.context.registers[0] = result;
    ready(t);
    log("woke TID " + std::to_string(t.id));
}

Thread* Kernel::waiter(Wait kind, Word object, Word pid) {
    Thread* next = nullptr;
    for (auto& [id, t] : threads_) {
        if (t.state == State::Blocked && t.wait.kind == kind && t.wait.object == object &&
            (!pid || t.pid == pid) && (!next || t.wait.order < next->wait.order)) {
            next = &t;
        }
    }
    return next;
}

Word Kernel::join_thread(Thread& t, Word id) {
    const auto it = threads_.find(id);
    if (it == threads_.end() || it->second.pid != t.pid || it->second.joined) return -3;
    auto& target = it->second;
    if (id == t.id) return -35;
    if (target.state == State::Terminated) {
        target.joined = true;
        return target.status;
    }
    block(t, {Wait::Thread, id});
    return 0;
}

void Kernel::finish_thread(Thread& t, Word status) {
    auto& p = processes_.at(t.pid);
    transition(t.state, State::Terminated);
    t.status = status;
    scheduler_.erase(t.id);
    if (current_ == t.id) current_ = 0;
    t.wait = {};
    interrupts_.cancel(t.id);
    log("exited TID " + std::to_string(t.id) + " status " + std::to_string(status));
    while (auto* joiner = waiter(Wait::Thread, t.id, p.id)) {
        t.joined = true;
        wake(*joiner, status);
    }
    release_locks(t);
    for (std::size_t i = 0; i < config_.stack_pages; ++i) {
        memory_.unmap(p.space, config_.stack_page(t.slot) + i);
    }
    if (std::all_of(p.threads.begin(), p.threads.end(), [this](Word id) {
        return threads_.at(id).state == State::Terminated;
    })) {
        kill(p.id, status);
    } else {
        update_process(p);
    }
}

} // namespace minios
