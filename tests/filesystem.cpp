#include "minios/host.hpp"
#include "minios/kernel.hpp"
#include "test.hpp"

#include <sstream>

using namespace minios;

int main() {
    TestStorage storage;
    Config config;
    config.disk_blocks = 64;
    config.swap_pages = 0;
    std::size_t capacity = 0;
    {
        VirtualDisk disk(config, storage.name());
        Filesystem fs(disk);
        capacity = fs.free_blocks();
        fs.create("/home", true);
        fs.create("/home/text");
        const auto fd = fs.open("/home/text");
        fs.write(fd, 254, {'A', 'B', 'C', 'D'});
        CHECK(fs.size(fd) == 258 && fs.free_blocks() == capacity - 2);
        CHECK((fs.read(fd, 252, 6) == Bytes{0, 0, 'A', 'B', 'C', 'D'}));
        fs.rename("/home/text", "/saved");
        CHECK((fs.read(fd, 255, 3) == Bytes{'B', 'C', 'D'}));
        try { fs.remove("/saved"); CHECK(false); } catch (const FileError& e) { CHECK(e.code == -16); }
        fs.close(fd);
        fs.remove("/home", true);

        const Bytes excessive((capacity - 1) * config.block_size, 1);
        try { fs.put("/too_large", excessive); CHECK(false); } catch (const FileError& e) { CHECK(e.code == -28); }
        CHECK(fs.list("/").size() == 1 && fs.free_blocks() == capacity - 2);
        const auto saved = fs.open("/saved");
        CHECK((fs.read(saved, 254, 4) == Bytes{'A', 'B', 'C', 'D'}));
        fs.close(saved);
        fs.put("/full", Bytes((capacity - 2) * config.block_size, 7));
        CHECK(fs.free_blocks() == 0);
        fs.remove("/full");
        CHECK(fs.free_blocks() == capacity - 2);
    }
    {
        VirtualDisk disk(config, storage.name());
        Filesystem fs(disk);
        CHECK(fs.list("/").size() == 1 && fs.free_blocks() == capacity - 2);
        const auto fd = fs.open("/saved");
        CHECK((fs.read(fd, 254, 4) == Bytes{'A', 'B', 'C', 'D'}));
        fs.close(fd);
        fs.remove("/saved");
        CHECK(fs.free_blocks() == capacity);
        fs.create("/a", true);
        fs.create("/a/b", true);
        try { fs.rename("/a", "/a/b/c"); CHECK(false); } catch (const FileError& e) { CHECK(e.code == -22); }
        try { fs.remove("/a", true); CHECK(false); } catch (const FileError& e) { CHECK(e.code == -39); }
        fs.format();
        CHECK(fs.list("/").empty());
    }

    TestStorage recovery;
    {
        VirtualDisk disk(config, recovery.name());
        Filesystem fs(disk);
        fs.put("/stable", {11}); // The second revision lives in bank 1.
        fs.put("/new", {22});    // The third revision lives in bank 0.
        auto header = disk.read(1);
        header[20] ^= 1;
        disk.write(1, header);
        disk.sync();
    }
    {
        VirtualDisk disk(config, recovery.name());
        Filesystem fs(disk);
        CHECK(fs.list("/").size() == 1 && fs.list("/").front().name == "stable");
        const auto fd = fs.open("/stable");
        CHECK(fs.read(fd, 0, 1) == Bytes{11});
        fs.close(fd);
    }

    std::ostringstream output;
    {
        Kernel kernel(config, &output, storage.name());
        kernel.add_source("file_demo", read_program_source("file_demo"));
        const auto pid = kernel.spawn("file_demo");
        kernel.add_source("leak", R"(
.string name "/guest"
MOV r0, 9
MOV r1, name
MOV r2, 6
SYSCALL
MOV r7, r0
HALT
)");
        kernel.run();
        CHECK(output.str() == "inside\n");
        CHECK(kernel.thread(kernel.process(pid).threads.front()).context.registers[4] == 7);
        CHECK(kernel.interrupts().delivered()[static_cast<std::size_t>(InterruptType::Disk)] == 2);
        const auto cleanup = kernel.spawn("leak");
        kernel.run();
        CHECK(kernel.thread(kernel.process(cleanup).threads.front()).context.registers[7] == 3);
        CHECK(kernel.process(cleanup).descriptors.empty() && kernel.filesystem().open_files() == 0);
        kernel.shutdown();
    }
    {
        Kernel kernel(config, nullptr, storage.name());
        auto& fs = kernel.filesystem();
        const auto fd = fs.open("/guest");
        CHECK((fs.read(fd, 0, 8) == Bytes{'i', 'n', 's', 'i', 'd', 'e', '\n'}));
        fs.close(fd);
    }
}
