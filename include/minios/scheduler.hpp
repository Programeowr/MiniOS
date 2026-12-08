#pragma once
#include "minios/config.hpp"
#include "minios/thread.hpp"

#include <deque>
#include <map>

namespace minios {

const char* policy_name(Policy policy);
Policy parse_policy(std::string_view policy);

struct Span {
    Tick start, end;
    Word tid;
};
struct Metrics {
    double wait = 0, turnaround = 0, response = 0, utilization = 0, throughput = 0;
    Tick switches = 0;
    Tick completed = 0;
};

class Scheduler {
public:
    void enqueue(Word id) { ready_.push_back(id); }
    void erase(Word id);
    Word next(const Config& config, Tick now, const std::map<Word, Process>& processes,
              const std::map<Word, Thread>& threads) const;
    bool preempt(const Config& config, Tick now, const Thread& current,
                 const std::map<Word, Process>& processes,
                 const std::map<Word, Thread>& threads) const;
    void account(Tick tick, Word tid);
    void complete(const Process& process);
    Metrics metrics(Tick now) const;
    const std::vector<Span>& gantt() const { return gantt_; }
private:
    std::deque<Word> ready_;
    std::vector<Span> gantt_;
    Tick busy_ = 0, switches_ = 0, completed_ = 0, waited_ = 0, elapsed_ = 0, response_ = 0;
};

} // namespace minios
