#include "minios/host.hpp"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace minios {
namespace {
[[noreturn]] void fail(const char* operation) {
    throw std::system_error(errno, std::generic_category(), operation);
}

void check_component(std::string_view name) {
    if (name.empty() || name == "." || name == ".." || name.find('/') != name.npos ||
        name.find('\0') != name.npos) {
        throw std::invalid_argument("expected one host path component");
    }
}

HostHandle checked(int fd, const char* operation) {
    if (fd < 0) fail(operation);
    return HostHandle(fd);
}

constexpr int directory_flags = O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW;
HostHandle open_root(const std::filesystem::path& root) {
    if (!root.is_absolute()) throw std::invalid_argument("project root must be absolute");
    auto fd = checked(::open("/", directory_flags), "open filesystem root");
    for (const auto& part : root.relative_path()) {
        if (part.empty()) continue;
        check_component(part.native());
        fd = checked(::openat(fd.get(), part.c_str(), directory_flags), "open project directory component");
    }
    return fd;
}

struct stat details(const HostHandle& file) {
    struct stat info{};
    if (::fstat(file.get(), &info) < 0) fail("inspect host file");
    return info;
}

void require_regular(const HostHandle& file) {
    const auto info = details(file);
    if (!S_ISREG(info.st_mode) || info.st_nlink != 1) {
        throw std::runtime_error("expected a regular file with exactly one hard link");
    }
}
} // namespace

HostHandle::~HostHandle() { if (fd_ >= 0) ::close(fd_); }
HostHandle::HostHandle(HostHandle&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
HostHandle& HostHandle::operator=(HostHandle&& other) noexcept {
    if (this != &other) {
        if (fd_ >= 0) ::close(fd_);
        fd_ = std::exchange(other.fd_, -1);
    }
    return *this;
}

HostDirectory::HostDirectory(const std::filesystem::path& root) : fd_(open_root(root)) {}
HostDirectory HostDirectory::child(std::string_view name, bool create) const {
    check_component(name);
    const std::string entry(name);
    if (create && ::mkdirat(fd_.get(), entry.c_str(), 0700) < 0 && errno != EEXIST) {
        fail("create storage directory");
    }
    return HostDirectory(checked(::openat(fd_.get(), entry.c_str(), directory_flags), "open child directory"));
}

HostHandle HostDirectory::regular(std::string_view name, bool writable, bool* created) const {
    check_component(name);
    const std::string entry(name);
    if (created) {
        if (!writable) throw std::invalid_argument("creating a file requires write access");
        const int fresh = ::openat(fd_.get(), entry.c_str(),
                                  O_RDWR | O_CLOEXEC | O_NOFOLLOW | O_CREAT | O_EXCL, 0600);
        if (fresh >= 0) {
            *created = true;
            return HostHandle(fresh);
        }
        if (errno != EEXIST) fail("create disk image");
        *created = false;
    }
    // Inspect an inert descriptor before opening anything for I/O. Reopen that same inode.
    const auto path = checked(::openat(fd_.get(), entry.c_str(), O_PATH | O_NOFOLLOW | O_CLOEXEC),
                              "locate confined file");
    require_regular(path);
    const auto fd_path = "/proc/self/fd/" + std::to_string(path.get());
    auto file = checked(::open(fd_path.c_str(), (writable ? O_RDWR : O_RDONLY) | O_CLOEXEC),
                        "open verified file");
    require_regular(file);
    return file;
}

std::uint64_t host_length(const HostHandle& file) {
    const auto length = details(file).st_size;
    if (length < 0) throw std::runtime_error("negative file size");
    return static_cast<std::uint64_t>(length);
}

void host_read(const HostHandle& file, std::size_t offset, std::uint8_t* dst, std::size_t size) {
    while (size) {
        const auto amount = ::pread(file.get(), dst, size, static_cast<off_t>(offset));
        if (amount < 0 && errno == EINTR) continue;
        if (amount < 0) fail("read confined file");
        if (amount == 0) throw std::runtime_error("unexpected end of confined file");
        const auto count = static_cast<std::size_t>(amount);
        offset += count;
        dst += count;
        size -= count;
    }
}

std::string read_program_source(std::string_view name) {
    if (!valid_program_name(name)) throw std::invalid_argument("expected a program name in programs/");
    const auto directory = HostDirectory(std::filesystem::path(MINIOS_PROJECT_ROOT)).child("programs");
    const auto file = directory.regular(std::string(name) + ".asm");
    const auto length = host_length(file);
    if (length > 128 * 1024) throw std::runtime_error("assembly source exceeds 128 KiB");
    std::string result(static_cast<std::size_t>(length), '\0');
    host_read(file, 0, reinterpret_cast<std::uint8_t*>(result.data()), result.size());
    return result;
}

void host_write(const HostHandle& file, std::size_t offset, const std::uint8_t* src, std::size_t size) {
    require_regular(file);
    while (size) {
        const auto amount = ::pwrite(file.get(), src, size, static_cast<off_t>(offset));
        if (amount < 0 && errno == EINTR) continue;
        if (amount < 0) fail("write confined file");
        if (amount == 0) throw std::runtime_error("zero-length confined file write");
        const auto count = static_cast<std::size_t>(amount);
        offset += count;
        src += count;
        size -= count;
    }
}

} // namespace minios
