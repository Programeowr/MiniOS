#include "minios/kernel.hpp"

#include <algorithm>
#include <limits>
#include <ostream>

namespace minios {

Kernel::Kernel(Config config, std::ostream* output, std::string_view storage)
    : config_(config), output_(output), interrupts_(cpu_), disk_(config_, storage), memory_(config_, disk_),
      filesystem_(disk_) {
    install_handlers();
}

Kernel::~Kernel() = default;

void Kernel::install_handlers() {
    interrupts_.on(InterruptType::Timer, [this](const Interrupt&) {
        log("TIMER interrupt");
        if (config_.policy == Policy::Mlfq && now_ % config_.aging == 0) {
            for (auto& item : threads_) item.second.queue_level = 0;
            if (current_) deschedule(threads_.at(current_));
        } else {
            preempt();
        }
    });
    interrupts_.on(InterruptType::Software, [this](const Interrupt&) { log("SOFTWARE trap"); });
    interrupts_.on(InterruptType::Wake, [this](const Interrupt& event) {
        wake(threads_.at(event.subject), event.value);
    });
    interrupts_.on(InterruptType::Disk, [this](const Interrupt& event) {
        log("DISK completion");
        if (event.subject) wake(threads_.at(event.subject), event.value);
    });
    interrupts_.on(InterruptType::PageFault, [this](const Interrupt& event) {
        log("page fault PID " + std::to_string(event.subject) + " address " + std::to_string(event.value));
        memory_.page_in(processes_.at(event.subject).space, event.value);
    });
    memory_.on_fault([this](Word pid, Word address) {
        interrupts_.trap({InterruptType::PageFault, pid, address});
    });
    memory_.on_swap([this] {
        log("queued swap DISK completion");
        interrupts_.post(now_ + config_.io_latency, {InterruptType::Disk, 0, 0, true});
    });
    memory_.on_eviction([this](std::size_t frame) {
        log("evicted frame " + std::to_string(frame));
    });
    interrupts_.on(InterruptType::Syscall, [this](const Interrupt& event) {
        syscall(threads_.at(event.subject));
    });
    interrupts_.on(InterruptType::Illegal, [this](const Interrupt& event) {
        kill(threads_.at(event.subject).pid, -4);
    });
    interrupts_.on(InterruptType::InvalidMemory, [this](const Interrupt& event) {
        kill(threads_.at(event.subject).pid, -11);
    });
}

void Kernel::log(const std::string& message) const {
    if (tracing_ && output_) *output_ << "[Tick " << now_ << "] " << message << '\n';
}

void Kernel::add_program(std::string name, Program program) {
    if (!valid_program_name(name)) throw std::invalid_argument("invalid program name");
    if (programs_.size() >= 128 && !has_program(name)) throw std::runtime_error("program catalog full");
    if (program.code.empty() || program.code.size() > 16384 ||
        program.data.size() > config_.data_pages * config_.page_size) {
        throw std::invalid_argument("program exceeds configured code or data limits");
    }
    programs_.insert_or_assign(std::move(name), std::make_shared<const Program>(std::move(program)));
}

void Kernel::add_source(std::string name, std::string_view source) {
    add_program(std::move(name), assemble(source, config_.address(1)));
}

bool Kernel::has_program(std::string_view name) const {
    return programs_.find(name) != programs_.end();
}

bool Kernel::has_active() const {
    return std::any_of(processes_.begin(), processes_.end(), [](const auto& item) {
        return item.second.state != State::Terminated;
    });
}

void Kernel::prune() {
    if (processes_.size() < config_.processes) return;
    const auto old = std::find_if(processes_.begin(), processes_.end(), [](const auto& item) {
        return item.second.state == State::Terminated && item.second.parent == 0;
    });
    if (old == processes_.end()) throw LimitError("process table full");
    for (const auto tid : old->second.threads) threads_.erase(tid);
    processes_.erase(old);
}

Word Kernel::spawn(std::string_view name, Word parent, Tick estimate, Word priority) {
    if (stopped_) throw std::logic_error("kernel is shut down");
    const auto code = programs_.find(name);
    if (code == programs_.end()) throw std::invalid_argument("unknown program");
    if (estimate == 0 || estimate > 2000000 || priority < 0 || priority > 1000) {
        throw std::invalid_argument("invalid estimate or priority");
    }
    if (parent && process(parent).state == State::Terminated) throw std::invalid_argument("parent exited");
    if (next_pid_ == std::numeric_limits<Word>::max() || next_tid_ == std::numeric_limits<Word>::max()) {
        throw LimitError("process or thread IDs exhausted");
    }
    prune();
    Process p;
    p.id = next_pid_++;
    p.parent = parent;
    p.name = std::string(name);
    p.arrival = now_;
    p.priority = priority;
    p.estimate = estimate;
    p.program = code->second;
    p.space.pid = p.id;
    memory_.allocate(p.space, 1, config_.data_pages, p.program->data);
    const auto pid = p.id;
    const auto inserted = processes_.emplace(pid, std::move(p)).first;
    if (create_thread(inserted->second, 0, 0) <= 0) {
        memory_.clear(inserted->second.space);
        processes_.erase(inserted);
        throw std::runtime_error("cannot create main thread");
    }
    return pid;
}

void Kernel::update_process(Process& p) {
    if (p.state == State::Terminated) return;
    State target = State::Blocked;
    if (!p.suspended) {
        for (const auto tid : p.threads) {
            const auto state = threads_.at(tid).state;
            if (state == State::Running) { target = state; break; }
            if (state == State::Ready) target = state;
        }
    }
    transition(p.state, target);
}

void Kernel::ready(Thread& t) {
    transition(t.state, State::Ready);
    t.wait = {};
    t.ready_since = now_;
    t.slice = 0;
    scheduler_.enqueue(t.id);
    update_process(processes_.at(t.pid));
}

void Kernel::deschedule(Thread& t) {
    if (t.id != current_ || t.state != State::Running) throw std::logic_error("thread is not running");
    current_ = 0;
    ready(t);
}

void Kernel::preempt() {
    if (!current_) return;
    auto& thread = threads_.at(current_);
    if (config_.policy == Policy::Mlfq && thread.slice >= config_.quantum * (1u << thread.queue_level)) {
        thread.queue_level = std::min(2u, thread.queue_level + 1);
        deschedule(thread);
    } else if (scheduler_.preempt(config_, now_, thread, processes_, threads_)) {
        deschedule(thread);
    }
}

void Kernel::kill(Word pid, Word status) {
    auto& p = processes_.at(pid);
    if (p.state == State::Terminated) throw std::logic_error("process already terminated");
    transition(p.state, State::Terminated);
    p.status = status;
    p.finished = now_;
    for (const auto tid : p.threads) {
        auto& t = threads_.at(tid);
        if (t.state != State::Terminated) {
            transition(t.state, State::Terminated);
            t.status = status;
        }
        t.wait = {};
        scheduler_.erase(tid);
        interrupts_.cancel(tid);
        if (tid == current_) current_ = 0;
    }
    p.program.reset();
    p.sync = {};
    while (!p.shared.empty()) shared_unmap(p, p.shared.begin()->first);
    memory_.clear(p.space);
    while (!p.descriptors.empty()) close_descriptor(p, p.descriptors.begin()->first);
    while (!p.queue_keys.empty()) queue_close(p, *p.queue_keys.begin());
    for (auto& item : processes_) {
        if (item.second.parent == pid) item.second.parent = 0;
    }
    const auto parent = p.parent;
    if (parent) {
        while (auto* joiner = waiter(Wait::Process, pid, parent)) {
            wake(*joiner, status);
            p.parent = 0;
        }
    }
    scheduler_.complete(p);
    log("exited PID " + std::to_string(pid) + " status " + std::to_string(status));
}

void Kernel::suspend(Word pid) {
    auto& p = processes_.at(pid);
    if (p.state == State::Terminated || p.suspended) throw std::logic_error("process cannot be suspended");
    p.suspended = true;
    if (current_ && threads_.at(current_).pid == pid) deschedule(threads_.at(current_));
    update_process(p);
}

void Kernel::resume(Word pid) {
    auto& p = processes_.at(pid);
    if (p.state == State::Terminated || !p.suspended) throw std::logic_error("process cannot be resumed");
    p.suspended = false;
    for (const auto tid : p.threads) {
        auto& t = threads_.at(tid);
        if (t.state == State::Ready) t.ready_since = now_;
    }
    update_process(p);
}

void Kernel::shutdown() {
    if (stopped_) return;
    for (auto& item : processes_) {
        if (item.second.state != State::Terminated) kill(item.first);
    }
    interrupts_.clear();
    console_.clear();
    stopped_ = true;
    disk_.sync();
}

void Kernel::set_policy(Policy policy) {
    if (has_active()) throw std::logic_error("scheduler changes require an idle system");
    config_.policy = policy;
}
void Kernel::set_quantum(Tick quantum) {
    if (has_active()) throw std::logic_error("quantum changes require an idle system");
    auto checked = config_;
    checked.quantum = quantum;
    checked.validate();
    config_.quantum = quantum;
}

void Kernel::dispatch() {
    if (current_) return;
    current_ = scheduler_.next(config_, now_, processes_, threads_);
    if (!current_) return;
    auto& t = threads_.at(current_);
    scheduler_.erase(current_);
    memory_.flush_tlb();
    transition(t.state, State::Running);
    update_process(processes_.at(t.pid));
    log("dispatch TID " + std::to_string(t.id));
}

void Kernel::check_user_access(const Process& p, Word address, std::size_t count, bool write) const {
    memory_.validate(p.space, address, count, write);
}

Bus Kernel::bus(Process& p, const Thread& t) {
    return {
        [this, &p](Word addr, std::uint8_t* out, std::size_t count) {
            memory_.read(p.space, addr, out, count);
        },
        [this, &p](Word addr, const std::uint8_t* in, std::size_t count) {
            memory_.write(p.space, addr, in, count);
        },
        t.stack_bottom, t.stack_top
    };
}

void Kernel::execute(Thread& t) {
    auto& p = processes_.at(t.pid);
    ++t.cpu;
    ++t.slice;
    if (!p.cpu++) p.first = now_ - 1;
    cpu_.context = t.context;
    cpu_.mode = Mode::User;
    try {
        const auto trap = cpu_.step(*p.program, bus(p, t));
        t.context = cpu_.context;
        if (tracing_) log("TID " + std::to_string(t.id) + " " + opcode_name(t.context.ir.opcode));
        if (trap == Trap::Halt) finish_thread(t, 0);
        if (trap == Trap::Software) interrupts_.trap({InterruptType::Software, t.id});
        if (trap == Trap::Syscall) interrupts_.trap({InterruptType::Syscall, t.id});
    } catch (const InstructionError& error) {
        t.context = cpu_.context;
        log(error.what());
        interrupts_.trap({InterruptType::Illegal, t.id});
    } catch (const MemoryError& error) {
        t.context = cpu_.context;
        log(error.what());
        interrupts_.trap({InterruptType::InvalidMemory, t.id});
    } catch (const LimitError& error) {
        t.context = cpu_.context;
        log(error.what());
        kill(p.id, -12);
    } catch (...) {
        cpu_.mode = Mode::Kernel;
        throw;
    }
    cpu_.mode = Mode::Kernel;
}

bool Kernel::can_progress() const {
    return !stopped_ && now_ < config_.max_ticks &&
           (current_ || scheduler_.next(config_, now_, processes_, threads_) || interrupts_.has_work());
}

bool Kernel::step() {
    if (stopped_ || now_ == config_.max_ticks) return false;
    interrupts_.deliver(now_);
    if (!interrupts_.masked(InterruptType::Timer)) preempt();
    dispatch();
    for (auto& item : processes_) {
        if (item.second.state == State::Ready) ++item.second.waiting;
    }
    scheduler_.account(now_, current_);
    ++now_;
    if (current_) execute(threads_.at(current_));
    log("queued TIMER interrupt");
    interrupts_.post(now_, {InterruptType::Timer});
    interrupts_.deliver(now_);
    return true;
}

Tick Kernel::run(Tick budget) {
    const auto start = now_;
    while (now_ - start < budget && can_progress()) step();
    return now_ - start;
}

} // namespace minios
