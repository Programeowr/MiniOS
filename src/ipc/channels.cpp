#include "minios/kernel.hpp"

namespace minios {

bool Kernel::valid_ipc_key(Word key) {
    return key > 0 && key <= 4096;
}

Word Kernel::copy_to_guest(Thread& t, Word address, const Bytes& bytes) {
    try {
        memory_.write(processes_.at(t.pid).space, address, bytes.data(), bytes.size());
    } catch (const MemoryError&) {
        return -14;
    } catch (const LimitError&) {
        return -12;
    }
    return static_cast<Word>(bytes.size());
}

Word Kernel::queue_open(Process& p, Word key, Word create) {
    if (!valid_ipc_key(key) || (create != 0 && create != 1)) return -22;
    auto found = queues_.find(key);
    if (found == queues_.end()) {
        if (!create) return -2;
        if (queues_.size() >= max_channels) return -28;
        found = queues_.try_emplace(key).first;
    }
    if (p.queue_keys.insert(key).second) ++found->second.members;
    return key;
}

Word Kernel::queue_close(Process& p, Word key) {
    if (!p.queue_keys.erase(key)) return -9;
    for (auto& [id, t] : threads_) {
        if (t.pid == p.id && t.state == State::Blocked && t.wait.object == key &&
            (t.wait.kind == Wait::QueueRead || t.wait.kind == Wait::QueueWrite)) {
            wake(t, -9);
        }
    }
    auto& queue = queues_.at(key);
    if (--queue.members == 0) queues_.erase(key);
    return 0;
}

Word Kernel::receive_message(Thread& t, MessageQueue& queue, Word address, std::size_t size) {
    const auto& message = queue.messages.front();
    if (message.size() > size) return -90;
    const auto result = copy_to_guest(t, address, message);
    if (result >= 0) queue.messages.pop_front();
    return result;
}

Word Kernel::queue_transfer(Thread& t, Word key, Word address, Word count, bool write) {
    if (count < 1 || static_cast<std::size_t>(count) > message_capacity) return -22;
    auto& p = processes_.at(t.pid);
    if (!p.queue_keys.count(key)) return -9;
    const auto size = static_cast<std::size_t>(count);
    auto& queue = queues_.at(key);
    if (write) {
        Bytes bytes(size);
        memory_.read(p.space, address, bytes.data(), bytes.size());
        if (queue.messages.size() == queue_capacity) {
            block(t, {Wait::QueueWrite, key, 0, size, std::move(bytes)});
            return 0;
        }
        queue.messages.push_back(std::move(bytes));
        service_queue(key);
        return count;
    }
    check_user_access(p, address, size, true);
    if (queue.messages.empty()) {
        block(t, {Wait::QueueRead, key, address, size});
        return 0;
    }
    const auto result = receive_message(t, queue, address, size);
    service_queue(key);
    return result;
}

void Kernel::service_queue(Word key) {
    auto& queue = queues_.at(key);
    for (;;) {
        if (!queue.messages.empty()) {
            if (auto* reader = waiter(Wait::QueueRead, key)) {
                const auto result = receive_message(*reader, queue, reader->wait.address, reader->wait.size);
                wake(*reader, result);
                continue;
            }
        }
        if (queue.messages.size() < queue_capacity) {
            if (auto* writer = waiter(Wait::QueueWrite, key)) {
                const auto size = writer->wait.size;
                queue.messages.push_back(std::move(writer->wait.bytes));
                wake(*writer, static_cast<Word>(size));
                continue;
            }
        }
        break;
    }
}

Word Kernel::shared_map(Process& p, Word key, Word slot, Word create) {
    if (!valid_ipc_key(key) || slot < 0 || static_cast<std::size_t>(slot) >= shared_slots ||
        (create != 0 && create != 1)) return -22;
    if (p.shared.count(slot)) return -17;
    auto found = shared_.find(key);
    auto page = found == shared_.end() ? nullptr : found->second.lock();
    if (!page) {
        if (!create) return -2;
        if (shared_.size() >= max_channels) return -28;
        page = std::make_shared<Page>();
    }
    const auto vpn = config_.shared_page() + static_cast<std::size_t>(slot);
    memory_.map(p.space, vpn, page, true);
    p.shared.emplace(slot, key);
    shared_[key] = page;
    return config_.address(vpn);
}

Word Kernel::shared_unmap(Process& p, Word slot) {
    const auto found = p.shared.find(slot);
    if (found == p.shared.end()) return -2;
    const auto key = found->second;
    p.shared.erase(found);
    memory_.unmap(p.space, config_.shared_page() + static_cast<std::size_t>(slot));
    if (shared_.at(key).expired()) shared_.erase(key);
    return 0;
}

} // namespace minios
