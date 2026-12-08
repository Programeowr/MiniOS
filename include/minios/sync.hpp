#pragma once
#include "minios/machine.hpp"

#include <map>

namespace minios {

constexpr Word max_sync_id = 64;
struct Semaphore {
    Word count;
    Word maximum;
};
struct SyncObjects {
    std::map<Word, Word> mutexes;
    std::map<Word, Word> spinlocks;
    std::map<Word, Semaphore> semaphores;
};

} // namespace minios
