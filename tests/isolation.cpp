#include "minios/kernel.hpp"
#include "test.hpp"

#include <fstream>
#include <iterator>
#include <sstream>

using namespace minios;
namespace fs = std::filesystem;

template<typename Action>
void rejects(Action attempt) {
    try { attempt(); CHECK(false); } catch (const std::exception&) {}
}

int main() {
    TestStorage outside;
    const auto sentinel = outside.path / "disk.img";
    {
        std::ofstream output(sentinel, std::ios::binary);
        output << "host sentinel";
        CHECK(output.good());
    }
    const auto host_data = [&] {
        std::ifstream input(sentinel, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    };

    Config config;
    TestStorage linked_image;
    fs::create_symlink(sentinel, linked_image.path / "disk.img");
    rejects([&] { VirtualDisk disk(config, linked_image.name()); });
    CHECK(host_data() == "host sentinel" && fs::is_symlink(linked_image.path / "disk.img"));

    TestStorage linked_directory;
    CHECK(fs::remove(linked_directory.path));
    fs::create_directory_symlink(outside.path, linked_directory.path);
    rejects([&] { VirtualDisk disk(config, linked_directory.name()); });

    TestStorage hard_link;
    fs::create_hard_link(sentinel, hard_link.path / "disk.img");
    rejects([&] { VirtualDisk disk(config, hard_link.name()); });
    CHECK(host_data() == "host sentinel" && fs::hard_link_count(sentinel) == 2);
    rejects([&] { VirtualDisk disk(config, "../" + outside.name()); });
    rejects([&] { VirtualDisk disk(config, outside.name()); }); // Existing foreign signature.
    CHECK(host_data() == "host sentinel");

    TestStorage storage;
    std::ostringstream console;
    Kernel kernel(config, &console, storage.name());
    rejects([&] { VirtualDisk other(config, storage.name()); });
    kernel.add_source("guest", R"(
.string escape "../../disk.img"
.string virtual_name "/disk.img"
MOV r0, 13
MOV r1, escape
MOV r2, 14
SYSCALL
MOV r4, r0
MOV r0, 9
MOV r1, virtual_name
MOV r2, 9
SYSCALL
MOV r5, r0
MOV r0, 13
SYSCALL
MOV r6, r0
MOV r0, 10
MOV r1, 3
MOV r2, virtual_name
MOV r3, 1
SYSCALL
MOV r7, r0
HALT
)");
    const auto pid = kernel.spawn("guest");
    kernel.run();
    const auto& r = kernel.thread(kernel.process(pid).threads.front()).context.registers;
    CHECK(r[4] == -13 && r[5] == -2 && r[6] == 0 && r[7] == -9);
    CHECK(kernel.filesystem().list("/").size() == 1);

    // The guest's empty /disk.img and its directory entries are distinct from the host image.
    kernel.filesystem().create("/guest-only");
    kernel.add_source("view", R"(
.string image "/disk.img"
.string root "/"
.word kind -1
.word size -1
.zero name 48
MOV r0, 38
MOV r1, image
MOV r2, 9
MOV r3, kind
SYSCALL
MOV r6, r0
LOAD r7, size
MOV r0, 39
MOV r1, root
MOV r2, 1
MOV r3, 1
MOV r4, name
MOV r5, 48
SYSCALL
MOV r3, r0
MOV r2, name
MOV r1, 1
MOV r0, 11
SYSCALL
HALT
)");
    const auto view = kernel.spawn("view");
    kernel.run();
    const auto& metadata = kernel.thread(kernel.process(view).threads.front()).context.registers;
    CHECK(metadata[6] == 0 && metadata[7] == 0 && fs::file_size(storage.path / "disk.img") > 0);
    CHECK(metadata[0] == 10 && console.str() == "guest-only");
    CHECK(host_data() == "host sentinel");
    CHECK(fs::is_regular_file(storage.path / "disk.img"));
    CHECK(std::distance(fs::directory_iterator(storage.path), fs::directory_iterator()) == 1);

    TestStorage limits;
    config.processes = 1;
    config.max_ticks = 8;
    Kernel limited(config, nullptr, limits.name());
    limited.add_source("loop", "JMP 0");
    const auto loop = limited.spawn("loop");
    try { limited.spawn("loop"); CHECK(false); } catch (const LimitError&) {}
    CHECK(limited.run() == 8 && !limited.step());
    limited.shutdown();
    CHECK(limited.process(loop).state == State::Terminated && limited.memory().resident() == 0);
}
