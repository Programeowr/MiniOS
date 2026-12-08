#pragma once
#include "minios/machine.hpp"

#include <filesystem>
#include <utility>

namespace minios {

// Only operator-side code and the virtual block device use host file handles.
class HostHandle {
public:
    explicit HostHandle(int fd) : fd_(fd) {}
    ~HostHandle();
    HostHandle(HostHandle&& other) noexcept;
    HostHandle& operator=(HostHandle&& other) noexcept;
    HostHandle(const HostHandle&) = delete;
    HostHandle& operator=(const HostHandle&) = delete;
    int get() const { return fd_; }
private:
    int fd_;
};

class HostDirectory {
public:
    explicit HostDirectory(const std::filesystem::path& root);
    HostDirectory child(std::string_view name, bool create = false) const;
    HostHandle regular(std::string_view name, bool writable = false, bool* created = nullptr) const;
private:
    explicit HostDirectory(HostHandle fd) : fd_(std::move(fd)) {}
    HostHandle fd_;
};

std::uint64_t host_length(const HostHandle& file);
void host_read(const HostHandle& file, std::size_t offset, std::uint8_t* dst, std::size_t size);
void host_write(const HostHandle& file, std::size_t offset, const std::uint8_t* src, std::size_t size);
std::string read_program_source(std::string_view name);

} // namespace minios
