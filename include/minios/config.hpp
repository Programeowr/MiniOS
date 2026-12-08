#pragma once
#include "minios/machine.hpp"

namespace minios {

enum class Policy { Fcfs, RoundRobin, Sjf, Srtf, Priority, Mlfq };
enum class Replacement { Fifo, Lru, Clock };
struct LimitError : std::runtime_error { using std::runtime_error::runtime_error; };

struct Config {
    std::size_t ram = 1024;
    std::size_t page_size = 64;
    std::size_t data_pages = 64;
    std::size_t stack_pages = 2;
    std::size_t processes = 32;
    std::size_t threads = 8;
    std::size_t tlb_entries = 8;
    std::size_t disk_blocks = 4096;
    std::size_t block_size = 256;
    std::size_t swap_pages = 256;
    Tick max_ticks = 200000;
    Tick quantum = 4;
    Tick aging = 16;
    Tick io_latency = 3;
    Policy policy = Policy::RoundRobin;
    Replacement replacement = Replacement::Clock;

    void validate() const;
    std::size_t stack_page(std::size_t slot) const { return 2 + data_pages + slot * (stack_pages + 1); }
    std::size_t shared_page() const { return stack_page(threads) - 1; }
    Word address(std::size_t page) const { return static_cast<Word>(page * page_size); }
};
constexpr std::size_t shared_slots = 16;
constexpr std::size_t max_transfer = 4096;
constexpr std::size_t max_console_output = 1024 * 1024;

} // namespace minios
