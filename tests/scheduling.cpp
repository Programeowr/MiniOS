#include "minios/kernel.hpp"
#include "test.hpp"

using namespace minios;

int main() {
    Config config;
    config.policy = Policy::Fcfs;
    config.quantum = 1;
    TestStorage storage;
    Kernel kernel(config, nullptr, storage.name());
    kernel.add_program("long", assemble("MOV r1, 7\nADD r1, 3\nHALT", 64));
    kernel.add_program("short", assemble("MOV r1, 20\nHALT", 64));
    const auto a = kernel.spawn("long");
    const auto b = kernel.spawn("short");
    try { kernel.set_policy(Policy::RoundRobin); CHECK(false); } catch (const std::logic_error&) {}
    CHECK(kernel.run() == 5);
    CHECK(kernel.gantt().size() == 2);
    CHECK(kernel.gantt()[0].end == 3 && kernel.gantt()[1].start == 3);
    CHECK(kernel.process(a).waiting == 0 && kernel.process(b).waiting == 3);
    CHECK(kernel.metrics().turnaround == 4 && kernel.metrics().switches == 2);

    kernel.set_policy(Policy::RoundRobin);
    const auto c = kernel.spawn("long");
    const auto d = kernel.spawn("short");
    CHECK(kernel.run() == 5);
    CHECK(kernel.gantt().size() == 7);
    CHECK(kernel.process(c).waiting == 2 && kernel.process(d).waiting == 2);
    CHECK(kernel.thread(kernel.process(c).threads[0]).context.registers[1] == 10);
    CHECK(kernel.thread(kernel.process(d).threads[0]).context.registers[1] == 20);
    CHECK(kernel.interrupts().delivered()[0] == 10);

    const auto e = kernel.spawn("long");
    kernel.suspend(e);
    CHECK(kernel.process(e).state == State::Blocked && kernel.run() == 0);
    kernel.resume(e);
    CHECK(kernel.process(e).state == State::Ready && kernel.run() == 3);
    CHECK(kernel.process(e).state == State::Terminated);
    CHECK(kernel.metrics().utilization == 1.0);
    CHECK(kernel.process(e).space.pages.empty());

    State state = State::New;
    try { transition(state, State::Running); CHECK(false); } catch (const std::logic_error&) {}

    Cpu cpu;
    cpu.mode = Mode::User;
    InterruptController irq(cpu);
    std::vector<Word> log;
    auto record = [&](const Interrupt& event) {
        CHECK(cpu.mode == Mode::Kernel);
        log.push_back(event.value);
    };
    irq.on(InterruptType::Disk, record);
    irq.on(InterruptType::Syscall, record);
    irq.mask(InterruptType::Disk, true);
    irq.post(2, {InterruptType::Disk, 0, 4});
    irq.post(1, {InterruptType::Disk, 0, 3});
    irq.deliver(2);
    irq.trap({InterruptType::Syscall, 0, 2});
    CHECK(cpu.mode == Mode::User && irq.pending() == 2 && log.size() == 1);
    irq.mask(InterruptType::Disk, false);
    irq.deliver(2);
    CHECK((log == std::vector<Word>{2, 3, 4}));
}
