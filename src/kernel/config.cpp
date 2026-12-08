#include "minios/config.hpp"

namespace minios {

void Config::validate() const {
    if (page_size < 16 || page_size > 4096 || (page_size & (page_size - 1)) ||
        ram < page_size || ram > 16 * 1024 * 1024 || ram % page_size) {
        throw std::invalid_argument("RAM must contain whole power-of-two pages of 16 to 4096 bytes");
    }
    if (!data_pages || data_pages > 1024 || !stack_pages || stack_pages > 16 ||
        !processes || processes > 128 || !threads || threads > 32 || tlb_entries > 128) {
        throw std::invalid_argument("invalid address-space, process, thread or TLB limit");
    }
    if (block_size < 64 || block_size > 4096 || (block_size & (block_size - 1)) ||
        disk_blocks < 32 || disk_blocks > (64 * 1024 * 1024) / block_size ||
        swap_pages > (disk_blocks / 2) / ((page_size + block_size - 1) / block_size)) {
        throw std::invalid_argument("invalid disk geometry or swap reservation");
    }
    if (!max_ticks || max_ticks > 2000000 || !quantum || quantum > 10000 ||
        !aging || aging > 2000000 || !io_latency || io_latency > 10000) {
        throw std::invalid_argument("invalid execution, quantum, aging or I/O limit");
    }
}

} // namespace minios
