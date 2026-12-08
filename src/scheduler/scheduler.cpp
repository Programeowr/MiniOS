#include "minios/scheduler.hpp"

#include <algorithm>

namespace minios {
namespace {
Tick remaining(const Process& p) { return p.estimate > p.cpu ? p.estimate - p.cpu : 1; }
Tick priority(const Process& p, const Thread& t, Tick now, Tick aging) {
    return static_cast<Tick>(p.priority) + (now - t.ready_since) / aging;
}
}

const char* policy_name(Policy policy) {
    switch (policy) {
    case Policy::Fcfs: return "fcfs";
    case Policy::RoundRobin: return "rr";
    case Policy::Sjf: return "sjf";
    case Policy::Srtf: return "srtf";
    case Policy::Priority: return "priority";
    case Policy::Mlfq: return "mlfq";
    }
    return "?";
}

Policy parse_policy(std::string_view policy) {
    if (policy == "fcfs") return Policy::Fcfs;
    if (policy == "rr") return Policy::RoundRobin;
    if (policy == "sjf") return Policy::Sjf;
    if (policy == "srtf") return Policy::Srtf;
    if (policy == "priority") return Policy::Priority;
    if (policy == "mlfq") return Policy::Mlfq;
    throw std::invalid_argument("expected fcfs, rr, sjf, srtf, priority or mlfq");
}

void Scheduler::erase(Word id) {
    const auto it = std::find(ready_.begin(), ready_.end(), id);
    if (it != ready_.end()) ready_.erase(it);
}
Word Scheduler::next(const Config& config, Tick now, const std::map<Word, Process>& processes,
                     const std::map<Word, Thread>& threads) const {
    const auto score = [&](const Thread& t, const Process& p) -> std::int64_t {
        switch (config.policy) {
        case Policy::Sjf: return static_cast<std::int64_t>(p.estimate);
        case Policy::Srtf: return static_cast<std::int64_t>(remaining(p));
        case Policy::Priority: return -static_cast<std::int64_t>(priority(p, t, now, config.aging));
        case Policy::Mlfq: return t.queue_level;
        default: return 0;
        }
    };
    Word selected = 0;
    std::int64_t best = 0;
    for (const auto tid : ready_) {
        const auto& thread = threads.at(tid);
        const auto& process = processes.at(thread.pid);
        if (process.suspended) continue;
        if (config.policy == Policy::Fcfs || config.policy == Policy::RoundRobin) return tid;
        const auto candidate = score(thread, process);
        if (!selected || candidate < best) {
            selected = tid;
            best = candidate;
        }
    }
    return selected;
}
bool Scheduler::preempt(const Config& config, Tick now, const Thread& current,
                        const std::map<Word, Process>& processes,
                        const std::map<Word, Thread>& threads) const {
    if (config.policy == Policy::Fcfs || config.policy == Policy::Sjf ||
        (config.policy == Policy::RoundRobin && current.slice < config.quantum)) return false;
    const auto tid = next(config, now, processes, threads);
    if (!tid) return false;
    const auto& candidate = threads.at(tid);
    const auto& running = processes.at(current.pid);
    const auto& waiting = processes.at(candidate.pid);
    switch (config.policy) {
    case Policy::RoundRobin: return true;
    case Policy::Srtf: return remaining(waiting) < remaining(running);
    case Policy::Priority:
        return priority(waiting, candidate, now, config.aging) >
               priority(running, current, now - current.slice, config.aging);
    case Policy::Mlfq: return candidate.queue_level < current.queue_level;
    default: return false;
    }
}

void Scheduler::account(Tick tick, Word tid) {
    if (tid) {
        ++busy_;
        if (gantt_.empty() || gantt_.back().tid != tid) ++switches_;
    }
    if (!gantt_.empty() && gantt_.back().tid == tid) gantt_.back().end = tick + 1;
    else gantt_.push_back({tick, tick + 1, tid});
}
void Scheduler::complete(const Process& process) {
    ++completed_;
    waited_ += process.waiting;
    elapsed_ += process.finished - process.arrival;
    if (process.cpu) response_ += process.first - process.arrival;
}
Metrics Scheduler::metrics(Tick now) const {
    Metrics m;
    m.completed = completed_;
    m.switches = switches_;
    if (completed_) {
        const double count = static_cast<double>(completed_);
        m.wait = static_cast<double>(waited_) / count;
        m.turnaround = static_cast<double>(elapsed_) / count;
        m.response = static_cast<double>(response_) / count;
    }
    if (now) {
        m.utilization = static_cast<double>(busy_) / static_cast<double>(now);
        m.throughput = static_cast<double>(completed_) / static_cast<double>(now);
    }
    return m;
}

} // namespace minios
