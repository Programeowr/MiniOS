#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace minios {

using Word = std::int32_t;
using Tick = std::uint64_t;
using Bytes = std::vector<std::uint8_t>;

enum class Mode { User, Kernel };
enum class Opcode { Load, Store, LoadByte, StoreByte, Mov, Add, Sub, Cmp, Jmp, Jz,
                    Push, Pop, Syscall, Software, Halt };
enum class Trap { None, Syscall, Software, Halt };

struct Operand {
    bool reg = false;
    Word value = 0;
};
struct Instruction {
    Opcode opcode;
    Operand first{};
    Operand second{};
};
struct Program {
    std::vector<Instruction> code;
    Bytes data;
};
struct Context {
    std::array<Word, 8> registers{};
    std::size_t pc = 0;
    Word sp = 0;
    Instruction ir{Opcode::Halt};
    bool zero = false;
};
struct MemoryError : std::runtime_error { using std::runtime_error::runtime_error; };
struct InstructionError : std::runtime_error { using std::runtime_error::runtime_error; };

class PhysicalMemory {
public:
    explicit PhysicalMemory(std::size_t size);
    std::size_t size() const { return bytes_.size(); }
    void read(std::size_t address, std::uint8_t* output, std::size_t count) const;
    void write(std::size_t address, const std::uint8_t* input, std::size_t count);
private:
    void check(std::size_t address, std::size_t count) const;
    Bytes bytes_;
};

struct Bus {
    std::function<void(Word, std::uint8_t*, std::size_t)> read;
    std::function<void(Word, const std::uint8_t*, std::size_t)> write;
    Word stack_bottom;
    Word stack_top;
};
class Cpu {
public:
    Context context;
    Mode mode = Mode::Kernel;
    Trap step(const Program& program, const Bus& bus);
private:
    Word value(Operand operand) const;
    Word& destination(Operand operand);
};

Word word_from_bits(std::uint32_t bits);
Word parse_word(std::string_view text);
Program assemble(std::string_view text, Word data_base = 16);
bool valid_program_name(std::string_view name);
const char* opcode_name(Opcode opcode);

} // namespace minios
