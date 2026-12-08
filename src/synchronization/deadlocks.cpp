#include "minios/kernel.hpp"

#include <algorithm>
#include <set>

namespace minios {

std::vector<std::vector<Word>> Kernel::deadlocks() const {
    std::map<Word, Word> edges;
    for (const auto& [id, t] : threads_) {
        if (t.state != State::Blocked) continue;
        if (t.wait.kind == Wait::Thread) edges.emplace(id, t.wait.object);
        if (t.wait.kind == Wait::Mutex || t.wait.kind == Wait::Spin) {
            const auto& sync = processes_.at(t.pid).sync;
            const auto& locks = t.wait.kind == Wait::Mutex ? sync.mutexes : sync.spinlocks;
            const auto owner = locks.find(t.wait.object);
            if (owner != locks.end() && owner->second) edges.emplace(id, owner->second);
        }
    }

    std::set<Word> visited;
    std::vector<std::vector<Word>> cycles;
    for (const auto& item : edges) {
        std::vector<Word> path;
        auto node = item.first;
        while (!visited.count(node) && edges.count(node)) {
            const auto repeated = std::find(path.begin(), path.end(), node);
            if (repeated != path.end()) {
                cycles.emplace_back(repeated, path.end());
                auto& cycle = cycles.back();
                std::rotate(cycle.begin(), std::min_element(cycle.begin(), cycle.end()), cycle.end());
                break;
            }
            path.push_back(node);
            node = edges.at(node);
        }
        visited.insert(path.begin(), path.end());
    }
    return cycles;
}

} // namespace minios
