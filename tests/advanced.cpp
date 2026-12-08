#include "minios/host.hpp"
#include "minios/kernel.hpp"
#include "test.hpp"

#include <algorithm>
#include <sstream>

using namespace minios;

std::string workload(unsigned instructions) {
    std::string code;
    for (unsigned i = 1; i < instructions; ++i) code += "MOV r0, 0\n";
    return code + "HALT";
}

int main() {
    TestStorage storage;
    Config config;
    config.quantum = 1;
    config.aging = 100;
    for (const auto policy : {Policy::Sjf, Policy::Srtf}) {
        config.policy = policy;
        Kernel kernel(config, nullptr, storage.name());
        kernel.add_source("long", workload(8));
        kernel.add_source("short", workload(2));
        const auto a = kernel.spawn("long", 0, 8);
        CHECK(kernel.step() && kernel.step());
        const auto b = kernel.spawn("short", 0, 2);
        CHECK(kernel.run() == 8);
        CHECK(kernel.process(a).finished == (policy == Policy::Sjf ? 8 : 10));
        CHECK(kernel.process(b).finished == (policy == Policy::Sjf ? 10 : 4));
    }

    config.policy = Policy::Priority;
    config.aging = 2;
    {
        Kernel kernel(config, nullptr, storage.name());
        kernel.add_source("long", workload(12));
        kernel.add_source("short", workload(2));
        const auto a = kernel.spawn("long", 0, 12, 3);
        const auto b = kernel.spawn("short", 0, 2, 0);
        kernel.run();
        CHECK(kernel.process(a).finished == 14 && kernel.process(b).first == 8);
        CHECK(kernel.process(b).finished == 10);
    }
    config.policy = Policy::Mlfq;
    config.aging = 100;
    {
        Kernel kernel(config, nullptr, storage.name());
        kernel.add_source("long", workload(8));
        kernel.add_source("short", workload(3));
        kernel.spawn("long");
        const auto b = kernel.spawn("short");
        kernel.run();
        CHECK(kernel.gantt().size() == 5 && kernel.gantt()[2].end == 4);
        CHECK(kernel.process(b).finished == 6 && kernel.metrics().switches == 5);
    }
    config.policy = Policy::RoundRobin;
    {
        Kernel kernel(config, nullptr, storage.name());
        kernel.add_source("work", workload(4));
        const auto a = kernel.spawn("work");
        const auto b = kernel.spawn("work");
        kernel.interrupts().mask(InterruptType::Timer, true);
        CHECK(kernel.step() && kernel.step());
        CHECK(kernel.gantt().size() == 1 && kernel.gantt().back().tid == kernel.process(a).threads.front());
        CHECK(kernel.interrupts().pending() == 1);
        kernel.interrupts().mask(InterruptType::Timer, false);
        CHECK(kernel.step());
        CHECK(kernel.gantt().back().tid == kernel.process(b).threads.front());
        kernel.shutdown();
    }
    config.ram = 2 * config.page_size;
    std::ostringstream output;
    Kernel kernel(config, &output, storage.name());
    const auto load = [&](const char* name) { kernel.add_source(name, read_program_source(name)); };
    load("ipc_demo");
    load("ipc_child");
    const auto parent = kernel.spawn("ipc_demo");
    kernel.run();
    CHECK(output.str() == "via pipe\n42\n");
    CHECK(kernel.process(parent).state == State::Terminated && kernel.memory().resident() == 0);
    CHECK(kernel.process(parent).descriptors.empty() && kernel.process(parent).shared.empty());

    kernel.add_source("queue_check", R"(
.string text "XY"
.zero result 4
MOV r0, 33
MOV r1, 7
MOV r2, 0
MOV r3, 0
SYSCALL
MOV r4, r0
MOV r0, 29
MOV r1, 8
SYSCALL
MOV r5, r0
MOV r0, 29
MOV r2, 1
SYSCALL
MOV r0, 30
MOV r2, text
MOV r3, 2
SYSCALL
MOV r0, 31
MOV r2, result
MOV r3, 1
SYSCALL
MOV r6, r0
MOV r0, 31
MOV r3, 2
SYSCALL
MOV r7, r0
HALT
)");
    const auto queue = kernel.spawn("queue_check");
    kernel.run();
    const auto& q = kernel.thread(kernel.process(queue).threads.front()).context.registers;
    CHECK(q[4] == -2 && q[5] == -2 && q[6] == -90 && q[7] == 2);

    kernel.add_source("full_pipe", R"(
.zero data 256
MOV r0, 28
MOV r1, 1
MOV r2, 7
SYSCALL
MOV r6, r0
MOV r0, 7
MOV r1, drain
MOV r2, r6
SYSCALL
MOV r5, r0
MOV r0, 11
MOV r1, r6
MOV r2, data
MOV r3, 256
SYSCALL
MOV r4, r0
MOV r0, 11
MOV r3, 1
SYSCALL
MOV r7, r0
MOV r0, 8
MOV r1, r5
SYSCALL
HALT
drain:
MOV r7, r1
MOV r0, 5
MOV r1, 50
SYSCALL
MOV r0, 10
MOV r1, r7
MOV r2, data
MOV r3, 1
SYSCALL
HALT
)");
    const auto pipe = kernel.spawn("full_pipe");
    const auto start = kernel.now();
    kernel.run();
    const auto& p = kernel.thread(kernel.process(pipe).threads.front()).context.registers;
    CHECK(p[4] == 256 && p[7] == 1);
    CHECK(std::any_of(kernel.gantt().begin(), kernel.gantt().end(), [&](const Span& span) {
        return span.start >= start && !span.tid && span.end - span.start > 5;
    }));

    load("deadlock");
    kernel.spawn("deadlock");
    kernel.run();
    const auto cycles = kernel.deadlocks();
    CHECK(cycles.size() == 1 && cycles.front().size() == 2 && !kernel.can_progress());
    kernel.shutdown();
    CHECK(kernel.deadlocks().empty() && !kernel.has_active());
}
