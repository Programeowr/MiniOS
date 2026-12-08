#include "minios/kernel.hpp"
#include "test.hpp"

#include <limits>

using namespace minios;

int main() {
    auto program = assemble(R"(
.word total 0
MOV r0, 2147483647
ADD r0, 1
PUSH r0
MOV r0, 0
POP r1
STORE r1, total
LOAD r2, total
CMP r2, -2147483648
JZ good
JMP -1
good: LOADB r3, total
MOV r0, 45
SUB r0, 3
STOREB r0, total
LOADB r4, total
INT
HALT
)", 64);
    TestStorage storage;
    Kernel kernel({}, nullptr, storage.name());
    kernel.add_program("machine", std::move(program));
    const auto pid = kernel.spawn("machine");
    kernel.run();
    const auto& context = kernel.thread(kernel.process(pid).threads.front()).context;
    const auto& registers = context.registers;
    CHECK(registers[0] == 42);
    CHECK(registers[1] == std::numeric_limits<Word>::min());
    CHECK(registers[2] == registers[1]);
    CHECK(registers[3] == 0 && registers[4] == 42);
    CHECK(context.ir.opcode == Opcode::Halt);

    kernel.add_source("stack", "POP r0\nHALT");
    kernel.add_source("guard", "LOAD r0, -4\nHALT");
    kernel.add_source("jump", "JMP -1");
    const auto stack = kernel.spawn("stack");
    const auto guard = kernel.spawn("guard");
    const auto jump = kernel.spawn("jump");
    kernel.run();
    CHECK(kernel.process(stack).status == -11);
    CHECK(kernel.process(guard).status == -11);
    CHECK(kernel.process(jump).status == -4);
    try { assemble("MOV r8, 1"); CHECK(false); } catch (const std::invalid_argument&) {}

    PhysicalMemory ram(16);
    const std::uint8_t in = 77;
    std::uint8_t out = 0;
    ram.write(15, &in, 1);
    ram.read(15, &out, 1);
    CHECK(out == in);
    try { ram.write(std::numeric_limits<std::size_t>::max(), &in, 1); CHECK(false); }
    catch (const MemoryError&) {}

    Config config;
    config.max_ticks = 7;
    TestStorage limited_storage;
    Kernel limited(config, nullptr, limited_storage.name());
    limited.add_source("loop", "JMP 0");
    limited.spawn("loop");
    while (limited.step()) {}
    CHECK(limited.now() == 7);
}
