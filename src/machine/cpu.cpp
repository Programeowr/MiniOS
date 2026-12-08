#include "minios/machine.hpp"

#include <algorithm>
#include <limits>

namespace minios {
namespace {
Word load(const Bus& bus, Word address, std::size_t count) {
    if (count == 4 && address % 4 != 0) throw MemoryError("unaligned word load");
    std::array<std::uint8_t, 4> bytes{};
    bus.read(address, bytes.data(), count);
    std::uint32_t bits = 0;
    for (std::size_t i = 0; i < count; ++i) bits |= std::uint32_t(bytes[i]) << (8 * i);
    return word_from_bits(bits);
}

void store(const Bus& bus, Word address, Word value, std::size_t count) {
    if (count == 4 && address % 4 != 0) throw MemoryError("unaligned word store");
    std::array<std::uint8_t, 4> bytes{};
    for (std::size_t i = 0; i < count; ++i) {
        bytes[i] = static_cast<std::uint8_t>(std::uint32_t(value) >> (8 * i));
    }
    bus.write(address, bytes.data(), count);
}
} // namespace

PhysicalMemory::PhysicalMemory(std::size_t size) : bytes_(size) {
    if (size == 0) throw std::invalid_argument("physical memory must be nonempty");
}

void PhysicalMemory::check(std::size_t address, std::size_t count) const {
    if (address > bytes_.size() || count > bytes_.size() - address) {
        throw MemoryError("physical address out of range");
    }
}

void PhysicalMemory::read(std::size_t address, std::uint8_t* output, std::size_t count) const {
    check(address, count);
    if (count != 0) std::copy_n(bytes_.data() + address, count, output);
}

void PhysicalMemory::write(std::size_t address, const std::uint8_t* input, std::size_t count) {
    check(address, count);
    if (count != 0) std::copy_n(input, count, bytes_.data() + address);
}

Word word_from_bits(std::uint32_t bits) {
    constexpr auto max = std::uint32_t(std::numeric_limits<Word>::max());
    if (bits <= max) return static_cast<Word>(bits);
    return -1 - static_cast<Word>(~bits);
}

Word Cpu::value(Operand operand) const {
    if (!operand.reg) return operand.value;
    if (operand.value < 0 || static_cast<std::size_t>(operand.value) >= context.registers.size()) {
        throw InstructionError("invalid register");
    }
    return context.registers[static_cast<std::size_t>(operand.value)];
}

Word& Cpu::destination(Operand operand) {
    if (!operand.reg) throw InstructionError("destination must be a register");
    value(operand);
    return context.registers[static_cast<std::size_t>(operand.value)];
}

Trap Cpu::step(const Program& program, const Bus& bus) {
    if (mode != Mode::User) throw InstructionError("guest execution requires user mode");
    if (context.pc >= program.code.size()) throw InstructionError("PC outside program");
    context.ir = program.code[context.pc++];
    const auto [opcode, first, second] = context.ir;
    switch (opcode) {
    case Opcode::Load: destination(first) = load(bus, value(second), 4); break;
    case Opcode::Store: store(bus, value(second), value(first), 4); break;
    case Opcode::LoadByte: destination(first) = load(bus, value(second), 1); break;
    case Opcode::StoreByte: store(bus, value(second), value(first), 1); break;
    case Opcode::Mov: destination(first) = value(second); break;
    case Opcode::Add:
        destination(first) = word_from_bits(std::uint32_t(value(first)) + std::uint32_t(value(second)));
        break;
    case Opcode::Sub:
        destination(first) = word_from_bits(std::uint32_t(value(first)) - std::uint32_t(value(second)));
        break;
    case Opcode::Cmp: context.zero = value(first) == value(second); break;
    case Opcode::Jmp:
    case Opcode::Jz:
        if (opcode == Opcode::Jmp || context.zero) {
            const auto target = value(first);
            if (target < 0 || static_cast<std::size_t>(target) >= program.code.size()) {
                throw InstructionError("jump outside program");
            }
            context.pc = static_cast<std::size_t>(target);
        }
        break;
    case Opcode::Push:
        if (context.sp > bus.stack_top || context.sp < bus.stack_bottom + 4) {
            throw MemoryError("stack overflow");
        }
        store(bus, context.sp - 4, value(first), 4);
        context.sp -= 4;
        break;
    case Opcode::Pop:
        if (context.sp < bus.stack_bottom || context.sp > bus.stack_top - 4) {
            throw MemoryError("stack underflow");
        }
        destination(first) = load(bus, context.sp, 4);
        context.sp += 4;
        break;
    case Opcode::Syscall: return Trap::Syscall;
    case Opcode::Software: return Trap::Software;
    case Opcode::Halt: return Trap::Halt;
    default: throw InstructionError("illegal opcode");
    }
    return Trap::None;
}

const char* opcode_name(Opcode opcode) {
    switch (opcode) {
    case Opcode::Load: return "LOAD";
    case Opcode::Store: return "STORE";
    case Opcode::LoadByte: return "LOADB";
    case Opcode::StoreByte: return "STOREB";
    case Opcode::Mov: return "MOV";
    case Opcode::Add: return "ADD";
    case Opcode::Sub: return "SUB";
    case Opcode::Cmp: return "CMP";
    case Opcode::Jmp: return "JMP";
    case Opcode::Jz: return "JZ";
    case Opcode::Push: return "PUSH";
    case Opcode::Pop: return "POP";
    case Opcode::Syscall: return "SYSCALL";
    case Opcode::Software: return "INT";
    case Opcode::Halt: return "HALT";
    }
    return "?";
}

} // namespace minios
