#include "minios/kernel.hpp"

#include <array>

namespace minios {

Word Kernel::free_descriptor(const Process& p) const {
    for (Word fd = 3; fd < 3 + max_descriptors; ++fd) {
        if (!p.descriptors.count(fd)) return fd;
    }
    return -24;
}

Word Kernel::file_open(Thread& t, Word address, Word length, Word access) {
    if (!access) access = 3;
    if (access < 1 || access > 3) return -22;
    auto& p = processes_.at(t.pid);
    const auto fd = free_descriptor(p);
    if (fd < 0) return fd;
    const auto inode = filesystem_.open(user_string(t, address, length));
    p.descriptors.emplace(fd, Descriptor{inode, access, 0});
    return fd;
}

Word Kernel::file_stat(Thread& t, Word path, Word length, Word address) {
    const auto entry = filesystem_.stat(user_string(t, path, length));
    // The guest record stores type and byte size as consecutive little-endian words.
    std::array<std::uint8_t, 2 * sizeof(Word)> record{};
    record[0] = static_cast<std::uint8_t>(entry.directory);
    for (std::size_t i = 0; i < sizeof(Word); ++i) {
        record[sizeof(Word) + i] = static_cast<std::uint8_t>(entry.size >> (8 * i));
    }
    memory_.write(processes_.at(t.pid).space, address, record.data(), record.size());
    return 0;
}

Word Kernel::read_directory(Thread& t, Word path, Word length, Word index, Word address, Word capacity) {
    if (index < 0 || capacity < 0 || static_cast<std::size_t>(capacity) > max_transfer) return -22;
    const auto entries = filesystem_.list(user_string(t, path, length));
    const auto position = static_cast<std::size_t>(index);
    if (position >= entries.size()) return 0;
    const auto& name = entries[position].name;
    if (name.size() > static_cast<std::size_t>(capacity)) return -90;
    memory_.write(processes_.at(t.pid).space, address,
                  reinterpret_cast<const std::uint8_t*>(name.data()), name.size());
    return static_cast<Word>(name.size());
}

Word Kernel::close_descriptor(Process& p, Word fd) {
    const auto found = p.descriptors.find(fd);
    if (found == p.descriptors.end()) return -9;
    const auto descriptor = found->second;
    if (!descriptor.pipe) filesystem_.close(descriptor.object);
    p.descriptors.erase(found);
    if (descriptor.pipe) pipe_close(p, fd, descriptor);
    return 0;
}

Word Kernel::seek(Thread& t, Word fd, Word distance, Word whence) {
    auto& descriptors = processes_.at(t.pid).descriptors;
    const auto found = descriptors.find(fd);
    if (found == descriptors.end()) return -9;
    auto& file = found->second;
    if (file.pipe) return -29;
    std::int64_t base = 0;
    switch (whence) {
    case 0: break;
    case 1: base = static_cast<std::int64_t>(file.offset); break;
    case 2: base = static_cast<std::int64_t>(filesystem_.size(file.object)); break;
    default: return -22;
    }
    const auto offset = base + distance;
    if (offset < 0 || static_cast<std::uint64_t>(offset) > disk_.block_size() * filesystem_.data_blocks()) return -22;
    file.offset = static_cast<std::size_t>(offset);
    return static_cast<Word>(offset);
}

Word Kernel::transfer(Thread& t, Word fd, Word address, Word count, bool write) {
    if (count < 0 || static_cast<std::size_t>(count) > max_transfer) return -22;
    const auto size = static_cast<std::size_t>(count);
    if (!write && fd == 0) return size ? console_read(t, address, size, true) : 0;
    if (write && (fd == 1 || fd == 2)) return size ? console_write(t, address, size) : 0;

    auto& p = processes_.at(t.pid);
    const auto found = p.descriptors.find(fd);
    if (found == p.descriptors.end() || !(found->second.access & (write ? 2 : 1))) return -9;
    if (!size) return 0;
    auto& file = found->second;
    check_user_access(p, address, size, !write);
    if (file.pipe) return pipe_transfer(t, fd, file.object, address, size, write);
    Word amount = count;
    if (write) {
        Bytes data(size);
        memory_.read(p.space, address, data.data(), data.size());
        filesystem_.write(file.object, file.offset, data);
    } else {
        const auto data = filesystem_.read(file.object, file.offset, size);
        memory_.write(p.space, address, data.data(), data.size());
        amount = static_cast<Word>(data.size());
    }
    file.offset += static_cast<std::size_t>(amount);
    log("queued DISK interrupt for TID " + std::to_string(t.id));
    interrupts_.post(now_ + config_.io_latency, {InterruptType::Disk, t.id, amount});
    block(t, {Wait::Disk});
    return 0;
}

} // namespace minios
