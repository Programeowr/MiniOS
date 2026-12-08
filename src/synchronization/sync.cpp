#include "minios/kernel.hpp"

namespace minios {
namespace {
bool valid_id(Word id) { return id > 0 && id <= max_sync_id; }
}

Word Kernel::lock(Thread& t, Word id, bool spin) {
    if (!valid_id(id)) return -22;
    auto& sync = processes_.at(t.pid).sync;
    auto& owner = (spin ? sync.spinlocks : sync.mutexes)[id];
    if (owner == t.id) return -35;
    if (owner) block(t, {spin ? Wait::Spin : Wait::Mutex, id});
    else owner = t.id;
    log("lock " + std::to_string(id) + " requested by TID " + std::to_string(t.id));
    return 0;
}

Word Kernel::unlock(Thread& t, Word id, bool spin) {
    if (!valid_id(id)) return -22;
    auto& sync = processes_.at(t.pid).sync;
    auto& locks = spin ? sync.spinlocks : sync.mutexes;
    const auto found = locks.find(id);
    if (found == locks.end() || found->second != t.id) return -1;
    auto* next = waiter(spin ? Wait::Spin : Wait::Mutex, id, t.pid);
    found->second = next ? next->id : 0;
    if (next) wake(*next, 0);
    log("lock " + std::to_string(id) + " released by TID " + std::to_string(t.id));
    return 0;
}

void Kernel::release_locks(Thread& t) {
    auto& sync = processes_.at(t.pid).sync;
    for (const auto& [id, owner] : sync.mutexes) if (owner == t.id) unlock(t, id, false);
    for (const auto& [id, owner] : sync.spinlocks) if (owner == t.id) unlock(t, id, true);
}

Word Kernel::semaphore_init(Thread& t, Word id, Word count, Word maximum) {
    if (!valid_id(id) || count < 0 || maximum < 1 || count > maximum || maximum > 65536) return -22;
    auto& semaphores = processes_.at(t.pid).sync.semaphores;
    return semaphores.emplace(id, Semaphore{count, maximum}).second ? 0 : -17;
}

Word Kernel::semaphore(Thread& t, Word id, bool signal) {
    auto& table = processes_.at(t.pid).sync.semaphores;
    const auto found = table.find(id);
    if (found == table.end()) return -22;
    auto& sem = found->second;
    if (signal) {
        if (auto* next = waiter(Wait::Semaphore, id, t.pid)) wake(*next, 0);
        else if (sem.count == sem.maximum) return -75;
        else ++sem.count;
    } else if (sem.count > 0) {
        --sem.count;
    } else {
        block(t, {Wait::Semaphore, id});
    }
    return 0;
}

Word Kernel::condition_wait(Thread& t, Word condition, Word mutex) {
    if (!valid_id(condition) || !valid_id(mutex)) return -22;
    auto& locks = processes_.at(t.pid).sync.mutexes;
    const auto found = locks.find(mutex);
    if (found == locks.end() || found->second != t.id) return -1;
    block(t, {Wait::Condition, condition, mutex});
    return unlock(t, mutex, false);
}

Word Kernel::condition_notify(Thread& t, Word condition, bool all) {
    if (!valid_id(condition)) return -22;
    auto& locks = processes_.at(t.pid).sync.mutexes;
    while (auto* next = waiter(Wait::Condition, condition, t.pid)) {
        const auto mutex = next->wait.address;
        auto& owner = locks.at(mutex);
        if (owner == 0) {
            owner = next->id;
            wake(*next, 0);
        } else {
            next->wait = {Wait::Mutex, mutex, 0, 0, {}, ++wait_order_};
        }
        if (!all) break;
    }
    return 0;
}

} // namespace minios
