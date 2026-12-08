#include "minios/host.hpp"
#include "minios/kernel.hpp"
#include "test.hpp"

using namespace minios;

int main() {
    Config config;
    config.quantum = 1;
    TestStorage storage;
    Kernel kernel(config, nullptr, storage.name());
    const auto start_demo = [&](const char* name) {
        kernel.add_source(name, read_program_source(name));
        return kernel.spawn(name);
    };
    const auto unlocked = start_demo("counter_race");
    const auto locked = start_demo("multithreaded_counter");
    kernel.run();
    CHECK(kernel.thread(kernel.process(unlocked).threads.front()).context.registers[6] == 1);
    CHECK(kernel.thread(kernel.process(locked).threads.front()).context.registers[6] == 2);
    CHECK(kernel.process(locked).state == State::Terminated);

    kernel.add_source("condition", R"(
MOV r0, 16
MOV r1, 2
SYSCALL
MOV r0, 7
MOV r1, child
SYSCALL
MOV r4, r0
MOV r0, 21
MOV r1, 1
MOV r2, 2
SYSCALL
MOV r0, 17
MOV r1, 2
SYSCALL
MOV r5, r0
MOV r0, 8
MOV r1, r4
SYSCALL
MOV r6, r0
HALT
child:
MOV r0, 16
MOV r1, 2
SYSCALL
MOV r0, 22
MOV r1, 1
SYSCALL
MOV r1, 27
MOV r0, 26
SYSCALL
)");
    const auto condition = kernel.spawn("condition");
    kernel.run();
    const auto& ctx = kernel.thread(kernel.process(condition).threads.front()).context;
    CHECK(ctx.registers[5] == 0 && ctx.registers[6] == 27);
    CHECK(kernel.process(condition).state == State::Terminated);

    kernel.add_source("semaphores", R"(
MOV r0, 20
MOV r1, 1
MOV r2, 0
MOV r3, 1
SYSCALL
MOV r0, 7
MOV r1, signal
SYSCALL
MOV r0, 18
MOV r1, 1
SYSCALL
MOV r4, r0
MOV r0, 24
MOV r1, 1
SYSCALL
MOV r0, 24
SYSCALL
MOV r5, r0
MOV r0, 25
SYSCALL
HALT
signal:
MOV r0, 19
MOV r1, 1
SYSCALL
HALT
)");
    const auto sem = kernel.spawn("semaphores");
    kernel.run();
    const auto& result = kernel.thread(kernel.process(sem).threads.front()).context.registers;
    CHECK(result[4] == 0 && result[5] == -35);
    CHECK(kernel.process(sem).state == State::Terminated);

    const auto demo = [&](const char* name) -> const Context& {
        const auto pid = start_demo(name);
        kernel.run();
        return kernel.thread(kernel.process(pid).threads.front()).context;
    };
    CHECK(demo("producer_consumer").registers[6] == 6);
    const auto& readers = demo("readers_writers");
    CHECK(readers.registers[6] == 42 && readers.registers[7] == 42);
    CHECK(demo("dining_philosophers").registers[7] == 3);
    demo("deadlock");
    CHECK(!kernel.can_progress());
    CHECK(kernel.processes().rbegin()->second.state == State::Blocked);
    kernel.shutdown();
    CHECK(kernel.processes().rbegin()->second.state == State::Terminated);
}
