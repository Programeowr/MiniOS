#pragma once
#include "minios/machine.hpp"
#include "minios/memory.hpp"
#include "minios/sync.hpp"

#include <memory>
#include <set>

namespace minios {

enum class State { New, Ready, Running, Blocked, Terminated };
constexpr Word max_descriptors = 32;
struct Descriptor {
    Word object, access;
    std::size_t offset;
    bool pipe = false;
};
const char* state_name(State state);
void transition(State& state, State target);

struct Process {
    Word id = 0;
    Word parent = 0;
    std::string name;
    State state = State::New;
    Word priority = 0;
    Tick estimate = 0;
    std::shared_ptr<const Program> program;
    AddressSpace space;
    SyncObjects sync;
    std::map<Word, Descriptor> descriptors;
    std::set<Word> queue_keys;
    std::map<Word, Word> shared;
    std::vector<Word> threads;
    Tick arrival = 0;
    Tick cpu = 0;
    Tick waiting = 0;
    Tick first = 0;
    Tick finished = 0;
    Word status = 0;
    bool suspended = false;
};

} // namespace minios
