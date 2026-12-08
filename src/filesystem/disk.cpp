#include "minios/disk.hpp"

#include <algorithm>
#include <cerrno>
#include <sys/file.h>
#include <system_error>
#include <unistd.h>

namespace minios {
namespace {
Config validated(Config config) {
    config.validate();
    return config;
}

HostDirectory storage_directory(std::string_view name) {
    constexpr std::string_view base = ".minios";
    if (name != base && (name.size() <= base.size() + 1 || name.size() > 64 ||
        name.substr(0, base.size() + 1) != ".minios-" ||
        name.substr(base.size() + 1).find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != name.npos)) {
        throw std::invalid_argument("storage name must be .minios or .minios-<name>");
    }
    return HostDirectory(std::filesystem::path(MINIOS_PROJECT_ROOT)).child(name, true);
}

[[noreturn]] void disk_error(const char* operation) {
    throw std::system_error(errno, std::generic_category(), operation);
}
} // namespace

VirtualDisk::VirtualDisk(const Config& config, std::string_view storage)
    : config_(validated(config)), directory_(storage_directory(storage)),
      image_(directory_.regular("disk.img", true, &fresh_)) {
    if (::flock(image_.get(), LOCK_EX | LOCK_NB) < 0) disk_error("lock disk image");
    const auto capacity = blocks() * block_size();
    const std::string geometry = "MINIOS-DISK-1\n" + std::to_string(block_size()) + "\n" +
                                 std::to_string(blocks()) + "\n" + std::to_string(config_.page_size) +
                                 "\n" + std::to_string(config_.swap_pages) + "\n";
    Bytes header(block_size());
    std::copy(geometry.begin(), geometry.end(), header.begin());
    if (fresh_) {
        if (::ftruncate(image_.get(), static_cast<off_t>(capacity)) < 0) disk_error("size disk image");
        host_write(image_, 0, header.data(), header.size());
        sync();
    } else if (host_length(image_) != capacity || read(0) != header) {
        throw std::runtime_error("disk image geometry or signature does not match the configuration");
    }
}

std::size_t VirtualDisk::blocks_per_page() const {
    return (config_.page_size + block_size() - 1) / block_size();
}

void VirtualDisk::check(std::size_t block) const {
    if (block >= blocks()) throw std::out_of_range("disk block out of range");
}
Bytes VirtualDisk::read(std::size_t block) const {
    check(block);
    Bytes bytes(block_size());
    host_read(image_, block * block_size(), bytes.data(), bytes.size());
    return bytes;
}
void VirtualDisk::write(std::size_t block, const Bytes& bytes) {
    check(block);
    if (block == 0 || bytes.size() != block_size()) throw std::invalid_argument("invalid block write");
    host_write(image_, block * block_size(), bytes.data(), bytes.size());
}
void VirtualDisk::sync() const {
    while (::fsync(image_.get()) < 0) {
        if (errno != EINTR) disk_error("flush disk image");
    }
}

} // namespace minios
