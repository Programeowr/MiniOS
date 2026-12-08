#include "minios/host.hpp"
#include "minios/kernel.hpp"
#include "test.hpp"

#include <sstream>

using namespace minios;

namespace {
void test_identity_and_ticks(Kernel& kernel) {
    kernel.add_source("identity", R"(
MOV r0, 35
SYSCALL
MOV r4, r0
MOV r0, 36
SYSCALL
MOV r5, r0
MOV r0, 7
MOV r1, worker
SYSCALL
MOV r6, r0
MOV r1, r0
MOV r0, 8
SYSCALL
MOV r7, r0
HALT
worker:
MOV r0, 36
SYSCALL
MOV r1, r0
MOV r0, 26
SYSCALL
)");
    const auto parent = kernel.spawn("identity");
    kernel.suspend(parent);
    const auto child = kernel.spawn("identity", parent);
    kernel.run();
    const auto& tids = kernel.process(child).threads;
    CHECK(tids.size() == 2 && kernel.process(child).state == State::Terminated);
    const auto& ids = kernel.thread(tids.front()).context.registers;
    CHECK(ids[4] == parent && ids[5] == tids.front());
    CHECK(ids[6] == tids.back() && ids[7] == tids.back() && ids[5] != ids[7]);

    const auto orphan = kernel.spawn("identity", parent);
    kernel.suspend(orphan);
    kernel.resume(parent);
    kernel.run();
    CHECK(kernel.thread(kernel.process(parent).threads.front()).context.registers[4] == 0);
    kernel.resume(orphan);
    kernel.run();
    CHECK(kernel.thread(kernel.process(orphan).threads.front()).context.registers[4] == 0);

    kernel.add_source("clock", R"(
MOV r0, 37
SYSCALL
MOV r6, r0
MOV r0, 5
MOV r1, 7
SYSCALL
MOV r0, 37
SYSCALL
HALT
)");
    const auto start = static_cast<Word>(kernel.now());
    const auto clock = kernel.spawn("clock");
    kernel.run();
    const auto& ticks = kernel.thread(kernel.process(clock).threads.front()).context.registers;
    CHECK(ticks[6] == start + 2 && ticks[0] == start + 15);
}

void test_metadata(Kernel& kernel) {
    auto& fs = kernel.filesystem();
    fs.create("/catalog", true);
    fs.put("/catalog/zz", Bytes(513, 'z'));
    fs.create("/catalog/a", true);
    const auto end = kernel.config().address(1 + kernel.config().data_pages);
    const auto last_word = std::to_string(end - 4);
    constexpr Word untouched = 0x21212121;

    // Keep copies of both output words and the last mapped data word before HALT releases memory.
    const auto query = [&](std::string_view path, const std::string& arguments) {
        std::ostringstream source;
        source << ".string path \"" << path << "\"\n"
               << ".word first " << untouched << "\n.word second " << untouched << '\n'
               << "MOV r0, -1\nSTORE r0, " << last_word << '\n'
               << "MOV r1, path\nMOV r2, " << path.size() << '\n'
               << arguments << "\nSYSCALL\n"
               << "LOAD r5, " << last_word << "\nLOAD r6, first\nLOAD r7, second\nHALT\n";
        kernel.add_source("metadata", source.str());
        const auto pid = kernel.spawn("metadata");
        kernel.run();
        CHECK(kernel.process(pid).state == State::Terminated && kernel.process(pid).status == 0);
        return kernel.thread(kernel.process(pid).threads.front()).context.registers;
    };
    const auto stat = [&](std::string_view path, std::string dst = "first") {
        return query(path, "MOV r0, 38\nMOV r3, " + dst);
    };
    const auto read_dir = [&](std::string_view path, Word index, Word capacity, std::string dst = "first") {
        return query(path, "MOV r0, 39\nMOV r3, " + std::to_string(index) + "\nMOV r4, " + dst +
                           "\nMOV r5, " + std::to_string(capacity));
    };

    auto r = stat("catalog/zz");
    CHECK(r[0] == 0 && r[6] == 0 && r[7] == 513);
    r = stat("/");
    CHECK(r[0] == 0 && r[6] == 1 && r[7] == 0);
    CHECK(stat("/missing")[0] == -2);
    CHECK(stat("../catalog")[0] == -13);
    CHECK(query("/", "MOV r0, 38\nMOV r1, -1\nMOV r3, first")[0] == -14);
    r = stat("/catalog", last_word);
    CHECK(r[0] == -14 && r[5] == -1);

    r = read_dir("/catalog", 0, 1);
    CHECK(r[0] == 1 && r[6] == 0x21212161); // "a!!!" in guest memory
    r = read_dir("/catalog", 1, 2);
    CHECK(r[0] == 2 && r[6] == 0x21217a7a); // "zz!!"
    r = read_dir("/catalog", 1, 1);
    CHECK(r[0] == -90 && r[6] == untouched);
    r = read_dir("/catalog", 2, 48);
    CHECK(r[0] == 0 && r[6] == untouched);
    CHECK(read_dir("/catalog/a", 0, 0)[0] == 0);
    CHECK(read_dir("/catalog/zz", 0, 48)[0] == -20);
    CHECK(read_dir("/catalog", -1, 48)[0] == -22);
    CHECK(read_dir("/catalog", 0, -1)[0] == -22);
    CHECK(read_dir("/catalog", 0, 4097)[0] == -22);
    CHECK(read_dir("../catalog", 0, 48)[0] == -13);
    r = read_dir("/catalog", 1, 2, std::to_string(end - 1));
    CHECK(r[0] == -14 && r[5] == -1);
    CHECK(fs.open_files() == 0);
}
} // namespace

int main() {
    std::ostringstream output;
    TestStorage storage;
    Kernel kernel({}, &output, storage.name());
    for (const auto* name : {"child", "hello", "process_demo"}) {
        kernel.add_source(name, read_program_source(name));
    }
    kernel.spawn("hello");
    const auto parent = kernel.spawn("process_demo");
    kernel.run();
    CHECK(kernel.process(parent).state == State::Terminated);
    CHECK(kernel.processes().size() == 3 && kernel.processes().rbegin()->second.status == 23);
    CHECK(output.str() == "Hello from MiniOS!\n23\n");
    CHECK(kernel.interrupts().delivered()[static_cast<std::size_t>(InterruptType::Wake)] == 1);

    kernel.add_source("console", R"(
.zero buffer 4
MOV r0, 10
MOV r1, 0
MOV r2, buffer
MOV r3, 2
SYSCALL
MOV r4, r0
MOV r0, 11
MOV r1, 1
SYSCALL
MOV r0, 11
MOV r2, -1
SYSCALL
MOV r5, r0
MOV r0, 9999
SYSCALL
MOV r6, r0
MOV r0, 6
SYSCALL
MOV r7, r0
HALT
)");
    const auto pid = kernel.spawn("console");
    kernel.run();
    CHECK(kernel.process(pid).state == State::Blocked && !kernel.can_progress());
    kernel.feed_console("\033X");
    kernel.run();
    const auto& r = kernel.thread(kernel.process(pid).threads.front()).context.registers;
    CHECK(r[4] == 2 && r[5] == -14 && r[6] == -38 && r[7] == pid);
    CHECK(output.str() == "Hello from MiniOS!\n23\n\\x1bX");

    kernel.add_source("escape", R"(
.string name "../programs/hello"
MOV r0, 2
MOV r1, name
MOV r2, 17
SYSCALL
HALT
)");
    const auto escape = kernel.spawn("escape");
    kernel.run();
    CHECK(kernel.thread(kernel.process(escape).threads.front()).context.registers[0] == -2);
    CHECK(kernel.processes().size() == 5);

    try { read_program_source("../hello"); CHECK(false); } catch (const std::invalid_argument&) {}
    test_identity_and_ticks(kernel);
    test_metadata(kernel);
}
