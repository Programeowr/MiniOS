#include "minios/machine.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <limits>
#include <map>
#include <sstream>

namespace minios {
namespace {
constexpr std::size_t source_limit = 128 * 1024;
constexpr std::size_t data_limit = 128 * 1024;
constexpr std::size_t instruction_limit = 16384;

struct Operation {
    const char* name;
    Opcode opcode;
    std::size_t arity;
    bool register_first;
};
constexpr Operation operations[] = {
    {"LOAD", Opcode::Load, 2, true}, {"STORE", Opcode::Store, 2, true},
    {"LOADB", Opcode::LoadByte, 2, true}, {"STOREB", Opcode::StoreByte, 2, true},
    {"MOV", Opcode::Mov, 2, true}, {"ADD", Opcode::Add, 2, true},
    {"SUB", Opcode::Sub, 2, true}, {"CMP", Opcode::Cmp, 2, true},
    {"JMP", Opcode::Jmp, 1, false}, {"JZ", Opcode::Jz, 1, false},
    {"PUSH", Opcode::Push, 1, false}, {"POP", Opcode::Pop, 1, true},
    {"SYSCALL", Opcode::Syscall, 0, false}, {"INT", Opcode::Software, 0, false},
    {"HALT", Opcode::Halt, 0, false}
};
struct Line { std::size_t number; std::string code; };

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

std::string_view token(std::string_view& text) {
    text = trim(text);
    const auto end = text.find_first_of(" \t");
    const auto result = text.substr(0, end);
    text.remove_prefix(result.size());
    text = trim(text);
    return result;
}

bool identifier(std::string_view name) {
    if (name.empty() || !(std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_')) {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](unsigned char ch) {
        return std::isalnum(ch) || ch == '_';
    });
}

std::string_view without_comment(std::string_view text) {
    bool quoted = false;
    bool escaped = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if (escaped) { escaped = false; continue; }
        if (quoted && ch == '\\') { escaped = true; continue; }
        if (ch == '"') quoted = !quoted;
        if (!quoted && (ch == ';' || ch == '#')) return text.substr(0, i);
    }
    return text;
}

Bytes quoted_bytes(std::string_view text) {
    if (text.empty() || text.front() != '"') throw std::invalid_argument("expected quoted string");
    Bytes result;
    for (std::size_t i = 1; i < text.size(); ++i) {
        char ch = text[i];
        if (ch == '"' && trim(text.substr(i + 1)).empty()) {
            result.push_back(0);
            return result;
        }
        if (ch == '"') throw std::invalid_argument("trailing text after string");
        if (ch == '\\' && ++i < text.size()) {
            switch (text[i]) {
            case 'n': ch = '\n'; break;
            case 't': ch = '\t'; break;
            case '"': ch = '"'; break;
            case '\\': ch = '\\'; break;
            default: throw std::invalid_argument("unknown string escape");
            }
        }
        result.push_back(static_cast<std::uint8_t>(ch));
    }
    throw std::invalid_argument("unterminated string");
}

Operand operand(std::string_view text, const std::map<std::string, Word>& symbols) {
    text = trim(text);
    if (text.size() == 2 && (text.front() == 'r' || text.front() == 'R') &&
        text.back() >= '0' && text.back() <= '7') {
        return {true, text.back() - '0'};
    }
    const auto symbol = symbols.find(std::string(text));
    return {false, symbol == symbols.end() ? parse_word(text) : symbol->second};
}
} // namespace

Word parse_word(std::string_view text) {
    if (text.empty()) throw std::invalid_argument("expected integer");
    const bool negative = text.front() == '-';
    if (negative || text.front() == '+') text.remove_prefix(1);
    int base = 10;
    if (text.substr(0, 2) == "0x" || text.substr(0, 2) == "0X") {
        text.remove_prefix(2);
        base = 16;
    }
    if (text.empty()) throw std::invalid_argument("expected integer");
    std::uint32_t number = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), number, base);
    const auto limit = std::uint32_t(std::numeric_limits<Word>::max()) + (negative ? 1u : 0u);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || number > limit) {
        throw std::invalid_argument("invalid integer or unknown symbol: " + std::string(text));
    }
    return word_from_bits(negative ? 0u - number : number);
}

Program assemble(std::string_view text, Word data_base) {
    if (text.size() > source_limit) throw std::invalid_argument("assembly source exceeds 128 KiB");
    if (data_base < 0 || data_base > std::numeric_limits<Word>::max() - static_cast<Word>(data_limit)) {
        throw std::invalid_argument("invalid data base");
    }
    Program program;
    std::vector<Line> instructions;
    std::map<std::string, Word> symbols{{"PAGE_SIZE", data_base}};
    const auto define = [&](std::string_view name, Word value) {
        if (!identifier(name) || !symbols.emplace(std::string(name), value).second) {
            throw std::invalid_argument("invalid or duplicate symbol: " + std::string(name));
        }
    };
    const auto fail = [](std::size_t line, const std::exception& error) {
        return std::invalid_argument("line " + std::to_string(line) + ": " + error.what());
    };
    std::istringstream source{std::string(text)};
    std::string raw;
    for (std::size_t line = 1; std::getline(source, raw); ++line) {
        try {
            auto code = trim(without_comment(raw));
            if (code.empty()) continue;
            auto head = token(code);
            if (head.back() == ':') {
                define(head.substr(0, head.size() - 1), static_cast<Word>(instructions.size()));
                if (code.empty()) continue;
                head = token(code);
            }
            if (head == ".string" || head == ".zero" || head == ".word") {
                const auto name = token(code);
                if (head != ".string") {
                    while (program.data.size() % 4 != 0) program.data.push_back(0);
                }
                define(name, data_base + static_cast<Word>(program.data.size()));
                Bytes bytes;
                if (head == ".string") {
                    bytes = quoted_bytes(code);
                } else if (head == ".zero") {
                    const auto count = parse_word(code);
                    if (count < 0 || static_cast<std::size_t>(count) > data_limit) {
                        throw std::invalid_argument("invalid .zero size");
                    }
                    bytes.resize(static_cast<std::size_t>(count));
                } else {
                    const auto bits = std::uint32_t(parse_word(code));
                    for (unsigned i = 0; i < 4; ++i) {
                        bytes.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
                    }
                }
                if (program.data.size() > data_limit || bytes.size() > data_limit - program.data.size()) {
                    throw std::invalid_argument("program data exceeds 128 KiB");
                }
                program.data.insert(program.data.end(), bytes.begin(), bytes.end());
            } else {
                if (instructions.size() == instruction_limit) {
                    throw std::invalid_argument("too many instructions");
                }
                instructions.push_back({line, std::string(head) + " " + std::string(code)});
            }
        } catch (const std::invalid_argument& error) {
            throw fail(line, error);
        }
    }
    for (const auto& line : instructions) {
        try {
            std::string_view code = line.code;
            const auto head = token(code);
            auto mnemonic = std::string(head);
            for (auto& ch : mnemonic) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            const auto op = std::find_if(std::begin(operations), std::end(operations),
                                         [&](const Operation& entry) { return mnemonic == entry.name; });
            if (op == std::end(operations)) throw std::invalid_argument("unknown opcode: " + mnemonic);
            Instruction instruction{op->opcode};
            const auto comma = code.find(',');
            if (op->arity == 0 && !code.empty()) throw std::invalid_argument("unexpected operand");
            if (op->arity == 1) instruction.first = operand(code, symbols);
            if (op->arity == 2) {
                if (comma == code.npos) throw std::invalid_argument("expected two comma-separated operands");
                instruction.first = operand(code.substr(0, comma), symbols);
                instruction.second = operand(code.substr(comma + 1), symbols);
            }
            if (op->register_first && !instruction.first.reg) {
                throw std::invalid_argument("first operand must be a register");
            }
            program.code.push_back(instruction);
        } catch (const std::invalid_argument& error) {
            throw fail(line.number, error);
        }
    }
    if (program.code.empty()) throw std::invalid_argument("assembly source has no instructions");
    return program;
}

bool valid_program_name(std::string_view name) {
    return !name.empty() && name.size() <= 64 &&
           name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == name.npos;
}

} // namespace minios
