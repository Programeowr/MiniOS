#pragma once
#include "minios/process.hpp"

namespace minios {

enum class Wait { None, Sleep, Disk, Process, Thread, Mutex, Spin, Semaphore, Condition,
                  Console, PipeRead, PipeWrite, QueueRead, QueueWrite };

struct Block {
    Wait kind = Wait::None;
    Word object = 0;
    Word address = 0;
    std::size_t size = 0;
    Bytes bytes{};
    Tick order = 0;
    Word descriptor = 0;
};

struct Thread {
    Word id = 0;
    Word pid = 0;
    State state = State::New;
    Context context;
    std::size_t slot = 0;
    Word stack_bottom = 0;
    Word stack_top = 0;
    Tick cpu = 0;
    Tick slice = 0;
    Tick ready_since = 0;
    unsigned queue_level = 0;
    Word status = 0;
    bool joined = false;
    Block wait;
};

} // namespace minios
