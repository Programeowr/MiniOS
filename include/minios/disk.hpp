#pragma once
#include "minios/config.hpp"
#include "minios/host.hpp"

namespace minios {

class VirtualDisk {
public:
    explicit VirtualDisk(const Config& config, std::string_view storage = ".minios");
    Bytes read(std::size_t block) const;
    void write(std::size_t block, const Bytes& bytes);
    void sync() const;
    std::size_t blocks() const { return config_.disk_blocks; }
    std::size_t block_size() const { return config_.block_size; }
    std::size_t blocks_per_page() const;
    std::size_t swap_base() const { return blocks() - config_.swap_pages * blocks_per_page(); }
private:
    void check(std::size_t block) const;
    Config config_;
    HostDirectory directory_;
    bool fresh_ = false;
    HostHandle image_;
};

} // namespace minios
