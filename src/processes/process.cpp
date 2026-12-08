#include "minios/process.hpp"

namespace minios {

const char* state_name(State state) {
    switch (state) {
    case State::New: return "NEW";
    case State::Ready: return "READY";
    case State::Running: return "RUNNING";
    case State::Blocked: return "BLOCKED";
    case State::Terminated: return "TERMINATED";
    }
    return "?";
}

void transition(State& state, State target) {
    if (state == target) return;
    if (state == State::Terminated || target == State::New ||
        (state == State::New && target != State::Ready && target != State::Terminated)) {
        throw std::logic_error("invalid simulated state transition");
    }
    state = target;
}

} // namespace minios
