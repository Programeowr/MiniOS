#include "minios/kernel.hpp"

#include <algorithm>

namespace minios {
namespace {
std::optional<Word> produce(Pipe& pipe, const Bytes& bytes) {
    if (!pipe.readers) return -32;
    if (pipe.bytes.size() == pipe_capacity) return std::nullopt;
    const auto count = std::min(bytes.size(), pipe_capacity - pipe.bytes.size());
    pipe.bytes.insert(pipe.bytes.end(), bytes.data(), bytes.data() + count);
    return static_cast<Word>(count);
}
}

Word Kernel::pipe_open(Process& p, Word key, Word flags) {
    if (!valid_ipc_key(key) || flags < 1 || flags > 7 || !(flags & 3)) return -22;
    const auto fd = free_descriptor(p);
    if (fd < 0) return fd;
    auto found = pipes_.find(key);
    if (found == pipes_.end()) {
        if (!(flags & 4)) return -2;
        if (pipes_.size() >= max_channels) return -28;
        found = pipes_.try_emplace(key).first;
    }
    p.descriptors.emplace(fd, Descriptor{key, flags & 3, 0, true});
    if (flags & 1) ++found->second.readers;
    if (flags & 2) ++found->second.writers;
    return fd;
}

std::optional<Word> Kernel::pipe_receive(Thread& t, Pipe& pipe, Word address, std::size_t size) {
    if (pipe.bytes.empty()) {
        if (pipe.writers) return std::nullopt;
        return 0;
    }
    const auto count = std::min(size, pipe.bytes.size());
    const Bytes data(pipe.bytes.begin(), pipe.bytes.begin() + static_cast<std::ptrdiff_t>(count));
    const auto result = copy_to_guest(t, address, data);
    if (result >= 0) pipe.bytes.erase(pipe.bytes.begin(), pipe.bytes.begin() + static_cast<std::ptrdiff_t>(count));
    return result;
}

Word Kernel::pipe_transfer(Thread& t, Word fd, Word key, Word address, std::size_t size, bool write) {
    auto& pipe = pipes_.at(key);
    if (write) {
        Bytes bytes(size);
        memory_.read(processes_.at(t.pid).space, address, bytes.data(), bytes.size());
        if (const auto result = produce(pipe, bytes)) {
            service_pipe(key);
            return *result;
        }
        block(t, {Wait::PipeWrite, key, 0, size, std::move(bytes), 0, fd});
    } else {
        if (const auto result = pipe_receive(t, pipe, address, size)) {
            service_pipe(key);
            return *result;
        }
        block(t, {Wait::PipeRead, key, address, size, {}, 0, fd});
    }
    return 0;
}

void Kernel::service_pipe(Word key) {
    auto& pipe = pipes_.at(key);
    for (;;) {
        if (auto* reader = waiter(Wait::PipeRead, key)) {
            if (const auto result = pipe_receive(*reader, pipe, reader->wait.address, reader->wait.size)) {
                wake(*reader, *result);
                continue;
            }
        }
        if (auto* writer = waiter(Wait::PipeWrite, key)) {
            if (const auto result = produce(pipe, writer->wait.bytes)) {
                wake(*writer, *result);
                continue;
            }
        }
        break;
    }
}

void Kernel::pipe_close(Process& p, Word fd, Descriptor descriptor) {
    auto& pipe = pipes_.at(descriptor.object);
    for (auto& [id, t] : threads_) {
        if (t.pid == p.id && t.state == State::Blocked && t.wait.descriptor == fd &&
            (t.wait.kind == Wait::PipeRead || t.wait.kind == Wait::PipeWrite)) {
            wake(t, -9);
        }
    }
    if (descriptor.access & 1) --pipe.readers;
    if (descriptor.access & 2) --pipe.writers;
    service_pipe(descriptor.object);
    if (!pipe.readers && !pipe.writers) pipes_.erase(descriptor.object);
}

} // namespace minios
