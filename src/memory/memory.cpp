#include "minios/memory.hpp"

#include <algorithm>

namespace minios {
namespace {
Config validated(Config config, const VirtualDisk& disk) {
    config.validate();
    if (disk.block_size() != config.block_size || disk.blocks() != config.disk_blocks ||
        disk.swap_base() != config.disk_blocks -
            config.swap_pages * ((config.page_size + config.block_size - 1) / config.block_size)) {
        throw std::invalid_argument("memory and disk swap geometry differ");
    }
    return config;
}
}

const char* replacement_name(Replacement policy) {
    switch (policy) {
    case Replacement::Fifo: return "fifo";
    case Replacement::Lru: return "lru";
    case Replacement::Clock: return "clock";
    }
    return "?";
}
Replacement parse_replacement(std::string_view name) {
    if (name == "fifo") return Replacement::Fifo;
    if (name == "lru") return Replacement::Lru;
    if (name == "clock") return Replacement::Clock;
    throw std::invalid_argument("expected fifo, lru or clock");
}

VirtualMemory::VirtualMemory(const Config& config, VirtualDisk& disk)
    : config_(validated(config, disk)), disk_(disk), ram_(config_.ram),
      frames_(config_.ram / config_.page_size), swap_(config_.swap_pages), tlb_(config_.tlb_entries) {}

void VirtualMemory::map(AddressSpace& space, std::size_t vpn, std::shared_ptr<Page> page, bool writable) {
    if (!vpn || vpn >= config_.shared_page() + shared_slots || !page ||
        page->initial.size() > config_.page_size) {
        throw MemoryError("invalid page mapping");
    }
    const auto result = space.pages.emplace(vpn, Mapping{std::move(page), writable});
    if (!result.second) throw MemoryError("virtual page already mapped");
    ++result.first->second.page->mappings;
}

void VirtualMemory::allocate(AddressSpace& space, std::size_t first, std::size_t count, const Bytes& data) {
    const auto limit = config_.shared_page() + shared_slots;
    if (!first || first > limit || count > limit - first || data.size() > count * config_.page_size) {
        throw MemoryError("invalid page allocation range");
    }
    std::size_t added = 0;
    try {
        for (; added < count; ++added) {
            const auto start = added * config_.page_size;
            auto page = std::make_shared<Page>();
            if (start < data.size()) {
                const auto size = std::min(config_.page_size, data.size() - start);
                page->initial.assign(data.data() + start, data.data() + start + size);
            }
            map(space, first + added, std::move(page), true);
        }
    } catch (...) {
        while (added) unmap(space, first + --added);
        throw;
    }
}

void VirtualMemory::unmap(AddressSpace& space, std::size_t vpn) {
    const auto it = space.pages.find(vpn);
    if (it == space.pages.end()) return;
    for (auto& cached : tlb_) if (cached && cached->pid == space.pid && cached->page == vpn) cached.reset();
    auto page = std::move(it->second.page);
    space.pages.erase(it);
    if (--page->mappings) return;
    if (page->frame) {
        frames_[*page->frame].reset();
        invalidate(*page->frame);
        page->frame.reset();
    }
    if (page->swap) {
        swap_[*page->swap] = false;
        page->swap.reset();
    }
    page->dirty = false;
    page->referenced = false;
}

void VirtualMemory::clear(AddressSpace& space) {
    while (!space.pages.empty()) unmap(space, space.pages.begin()->first);
}

void VirtualMemory::validate(const AddressSpace& space, Word address, std::size_t size, bool write) const {
    if (size == 0) return;
    const auto end = static_cast<std::size_t>(config_.address(config_.shared_page() + shared_slots));
    if (address < 0 || static_cast<std::size_t>(address) >= end || size > end - static_cast<std::size_t>(address)) {
        throw MemoryError("virtual address out of range");
    }
    const auto start = static_cast<std::size_t>(address);
    const auto last = (start + size - 1) / config_.page_size;
    for (auto vpn = start / config_.page_size; vpn <= last; ++vpn) {
        const auto page = space.pages.find(vpn);
        if (page == space.pages.end() || (write && !page->second.writable)) {
            throw MemoryError("unmapped or protected virtual page");
        }
    }
}

std::size_t VirtualMemory::translate(AddressSpace& space, Word address, bool write) {
    const auto vpn = static_cast<std::size_t>(address) / config_.page_size;
    const auto cached = std::find_if(tlb_.begin(), tlb_.end(), [&](const auto& entry) {
        return entry && entry->pid == space.pid && entry->page == vpn;
    });
    std::size_t frame;
    if (cached != tlb_.end()) {
        ++stats_.tlb_hits;
        ++stats_.hits;
        frame = (*cached)->frame;
    } else {
        ++stats_.tlb_misses;
        auto& page = *space.pages.at(vpn).page;
        if (page.frame) {
            ++stats_.hits;
        } else {
            ++stats_.faults;
            if (fault_) fault_(space.pid, address);
            else page_in(space, address);
        }
        if (!page.frame) throw std::logic_error("page fault handler did not map a frame");
        frame = *page.frame;
        if (!tlb_.empty()) {
            tlb_[tlb_cursor_] = TlbEntry{space.pid, vpn, frame};
            tlb_cursor_ = (tlb_cursor_ + 1) % tlb_.size();
        }
    }
    auto& page = *frames_[frame];
    page.accessed = ++sequence_;
    page.referenced = true;
    page.dirty = page.dirty || write;
    return frame * config_.page_size + static_cast<std::size_t>(address) % config_.page_size;
}

void VirtualMemory::read(AddressSpace& space, Word address, std::uint8_t* bytes, std::size_t size) {
    validate(space, address, size, false);
    while (size) {
        const auto physical = translate(space, address, false);
        const auto count = std::min(size, config_.page_size - physical % config_.page_size);
        ram_.read(physical, bytes, count);
        address += static_cast<Word>(count);
        bytes += count;
        size -= count;
    }
}
void VirtualMemory::write(AddressSpace& space, Word address, const std::uint8_t* bytes, std::size_t size) {
    validate(space, address, size, true);
    while (size) {
        const auto physical = translate(space, address, true);
        const auto count = std::min(size, config_.page_size - physical % config_.page_size);
        ram_.write(physical, bytes, count);
        address += static_cast<Word>(count);
        bytes += count;
        size -= count;
    }
}

void VirtualMemory::page_in(AddressSpace& space, Word address) {
    validate(space, address, 1, false);
    auto page = space.pages.at(static_cast<std::size_t>(address) / config_.page_size).page;
    if (page->frame) return;
    const auto frame = choose_frame();
    if (frames_[frame]) evict(frame);
    Bytes bytes(config_.page_size);
    if (page->swap) bytes = read_swap(*page->swap);
    else std::copy(page->initial.begin(), page->initial.end(), bytes.begin());
    ram_.write(frame * config_.page_size, bytes.data(), bytes.size());
    page->frame = frame;
    page->loaded = ++sequence_;
    frames_[frame] = std::move(page);
}

std::size_t VirtualMemory::choose_frame() {
    const auto free = std::find(frames_.begin(), frames_.end(), nullptr);
    if (free != frames_.end()) return static_cast<std::size_t>(free - frames_.begin());

    const bool swap_space = std::find(swap_.begin(), swap_.end(), false) != swap_.end();
    const auto can_evict = [swap_space](const Page& page) { return !page.dirty || page.swap || swap_space; };
    if (config_.replacement == Replacement::Clock) {
        for (std::size_t i = 0; i < frames_.size() * 2; ++i) {
            const auto frame = clock_;
            clock_ = (clock_ + 1) % frames_.size();
            auto& page = *frames_[frame];
            if (!can_evict(page)) continue;
            if (!page.referenced) return frame;
            page.referenced = false;
        }
    } else {
        std::optional<std::size_t> victim;
        const auto key = [this](const Page& page) {
            return config_.replacement == Replacement::Fifo ? page.loaded : page.accessed;
        };
        for (std::size_t i = 0; i < frames_.size(); ++i) {
            if (can_evict(*frames_[i]) && (!victim || key(*frames_[i]) < key(*frames_[*victim]))) victim = i;
        }
        if (victim) return *victim;
    }
    throw LimitError("RAM and disk swap exhausted");
}

void VirtualMemory::evict(std::size_t frame) {
    auto& page = *frames_[frame];
    if (page.dirty) {
        const auto slot = page.swap ? *page.swap : static_cast<std::size_t>(
            std::find(swap_.begin(), swap_.end(), false) - swap_.begin());
        Bytes data(config_.page_size);
        ram_.read(frame * config_.page_size, data.data(), data.size());
        write_swap(slot, data);
        swap_[slot] = true;
        page.swap = slot;
        page.dirty = false;
    }
    page.frame.reset();
    page.referenced = false;
    frames_[frame].reset();
    invalidate(frame);
    ++stats_.replacements;
    if (evicted_) evicted_(frame);
}

void VirtualMemory::write_swap(std::size_t slot, const Bytes& bytes) {
    const auto base = disk_.swap_base() + slot * disk_.blocks_per_page();
    for (std::size_t i = 0; i < disk_.blocks_per_page(); ++i) {
        Bytes block(disk_.block_size());
        const auto offset = i * block.size();
        std::copy_n(bytes.data() + offset, std::min(block.size(), bytes.size() - offset), block.data());
        disk_.write(base + i, block);
    }
    ++stats_.swap_writes;
    if (swapped_) swapped_();
}
Bytes VirtualMemory::read_swap(std::size_t slot) {
    const auto base = disk_.swap_base() + slot * disk_.blocks_per_page();
    Bytes bytes(config_.page_size);
    for (std::size_t i = 0; i < disk_.blocks_per_page(); ++i) {
        const auto block = disk_.read(base + i);
        const auto offset = i * block.size();
        std::copy_n(block.data(), std::min(block.size(), bytes.size() - offset), bytes.data() + offset);
    }
    ++stats_.swap_reads;
    if (swapped_) swapped_();
    return bytes;
}

void VirtualMemory::invalidate(std::size_t frame) {
    for (auto& entry : tlb_) if (entry && entry->frame == frame) entry.reset();
}
void VirtualMemory::flush_tlb() {
    for (auto& entry : tlb_) entry.reset();
    tlb_cursor_ = 0;
}
std::size_t VirtualMemory::resident() const {
    return static_cast<std::size_t>(std::count_if(frames_.begin(), frames_.end(), [](const auto& p) {
        return bool(p);
    }));
}
std::size_t VirtualMemory::used_swap() const {
    return static_cast<std::size_t>(std::count(swap_.begin(), swap_.end(), true));
}

} // namespace minios
