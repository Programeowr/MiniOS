#pragma once
#include "minios/disk.hpp"

#include <map>
#include <memory>
#include <optional>

namespace minios {

struct Page {
    Bytes initial;
    std::optional<std::size_t> frame, swap;
    std::size_t mappings = 0;
    Tick loaded = 0, accessed = 0;
    bool dirty = false, referenced = false;
};

struct Mapping {
    std::shared_ptr<Page> page;
    bool writable;
};
struct AddressSpace {
    Word pid = 0;
    std::map<std::size_t, Mapping> pages;
};

struct MemoryStats {
    Tick faults = 0, hits = 0, replacements = 0;
    Tick tlb_hits = 0, tlb_misses = 0;
    Tick swap_reads = 0, swap_writes = 0;
};
struct TlbEntry {
    Word pid;
    std::size_t page, frame;
};

const char* replacement_name(Replacement policy);
Replacement parse_replacement(std::string_view name);

class VirtualMemory {
public:
    VirtualMemory(const Config& config, VirtualDisk& disk);
    void map(AddressSpace& space, std::size_t vpn, std::shared_ptr<Page> page, bool writable);
    void allocate(AddressSpace& space, std::size_t first, std::size_t count, const Bytes& data = {});
    void unmap(AddressSpace& space, std::size_t vpn);
    void clear(AddressSpace& space);
    void validate(const AddressSpace& space, Word address, std::size_t size, bool write) const;
    void read(AddressSpace& space, Word address, std::uint8_t* bytes, std::size_t size);
    void write(AddressSpace& space, Word address, const std::uint8_t* bytes, std::size_t size);

    void page_in(AddressSpace& space, Word address);
    void on_fault(std::function<void(Word, Word)> handler) { fault_ = std::move(handler); }
    void on_swap(std::function<void()> handler) { swapped_ = std::move(handler); }
    void on_eviction(std::function<void(std::size_t)> handler) { evicted_ = std::move(handler); }
    void flush_tlb();
    const auto& tlb() const { return tlb_; }
    const MemoryStats& stats() const { return stats_; }
    std::size_t frames() const { return frames_.size(); }
    std::size_t resident() const;
    std::size_t used_swap() const;
private:
    std::size_t translate(AddressSpace& space, Word address, bool write);
    std::size_t choose_frame();
    void evict(std::size_t frame);
    void invalidate(std::size_t frame);
    void write_swap(std::size_t slot, const Bytes& bytes);
    Bytes read_swap(std::size_t slot);

    Config config_;
    VirtualDisk& disk_;
    PhysicalMemory ram_;
    std::vector<std::shared_ptr<Page>> frames_;
    std::vector<bool> swap_;
    std::vector<std::optional<TlbEntry>> tlb_;
    std::size_t clock_ = 0, tlb_cursor_ = 0;
    Tick sequence_ = 0;
    MemoryStats stats_;
    std::function<void(Word, Word)> fault_;
    std::function<void()> swapped_;
    std::function<void(std::size_t)> evicted_;
};

} // namespace minios
