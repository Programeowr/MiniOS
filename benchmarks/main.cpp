#include "minios/host.hpp"
#include "minios/kernel.hpp"

#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>

namespace {
using namespace minios;
using Clock = std::chrono::steady_clock;
constexpr std::string_view storage = ".minios-benchmarks";

struct Row {
    std::string_view suite, variant;
    std::optional<Metrics> scheduling;
    std::optional<MemoryStats> memory;
    double ram_utilization = 0;
    std::optional<Word> counter;
    double host_ms = 0;
};

double milliseconds(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void report(const Row& row) {
    std::cout << row.suite << ',' << row.variant;
    if (row.scheduling) {
        const auto& m = *row.scheduling;
        std::cout << ',' << m.wait << ',' << m.turnaround << ',' << m.response << ',' << m.throughput
                  << ',' << m.utilization << ',' << m.switches;
    } else {
        std::cout << ",,,,,,";
    }
    if (row.memory) {
        const auto& m = *row.memory;
        std::cout << ',' << m.faults << ',' << m.replacements << ',' << m.swap_reads << ',' << m.swap_writes
                  << ',' << row.ram_utilization;
    } else {
        std::cout << ",,,,,";
    }
    std::cout << ',';
    if (row.counter) std::cout << *row.counter;
    std::cout << ',' << row.host_ms << '\n';
}

std::string cpu_work(unsigned instructions) {
    std::string text;
    for (unsigned i = 1; i < instructions; ++i) text += "ADD r0, 1\n";
    return text + "HALT";
}

void scheduling() {
    struct Job { const char* name; Tick arrival; unsigned instructions; Tick estimate; Word priority; };
    constexpr Job jobs[]{
        {"job_a", 0, 18, 16, 1}, {"job_b", 0, 6, 7, 2},
        {"job_c", 2, 3, 3, 0}, {"job_d", 5, 9, 11, 3},
        {"job_e", 8, 4, 5, 1}
    };
    for (const auto policy : {Policy::Fcfs, Policy::RoundRobin, Policy::Sjf, Policy::Srtf,
                             Policy::Priority, Policy::Mlfq}) {
        Config config;
        config.policy = policy;
        config.quantum = 3;
        config.aging = 12;
        Kernel kernel(config, nullptr, storage);
        for (const auto& job : jobs) kernel.add_source(job.name, cpu_work(job.instructions));
        const auto start = Clock::now();
        for (const auto& job : jobs) {
            while (kernel.now() < job.arrival) kernel.step();
            kernel.spawn(job.name, 0, job.estimate, job.priority);
        }
        kernel.run();
        const auto host_ms = milliseconds(start);
        const auto m = kernel.metrics();
        if (m.completed != std::size(jobs) || kernel.now() != 40) throw std::logic_error("incomplete scheduling workload");
        report({"scheduling", policy_name(policy), m, std::nullopt, 0, std::nullopt, host_ms});
        kernel.shutdown();
    }
}

void paging() {
    constexpr unsigned references[]{1, 2, 3, 4, 2, 5, 2, 1, 2, 3, 1, 4, 1, 2, 5, 1, 3, 4};
    Config config;
    config.ram = 3 * config.page_size;
    VirtualDisk disk(config, storage);
    for (const auto policy : {Replacement::Fifo, Replacement::Lru, Replacement::Clock}) {
        config.replacement = policy;
        VirtualMemory vm(config, disk);
        AddressSpace space{1, {}};
        vm.allocate(space, 1, 5);
        std::array<std::uint8_t, 6> expected{};
        const auto start = Clock::now();
        for (std::size_t i = 0; i < std::size(references); ++i) {
            const auto page = references[i];
            const auto address = config.address(page);
            if (i % 3 == 0) {
                expected[page] = static_cast<std::uint8_t>(i + 1);
                vm.write(space, address, &expected[page], 1);
            } else {
                std::uint8_t byte = 0;
                vm.read(space, address, &byte, 1);
                if (byte != expected[page]) throw std::logic_error("page contents changed in benchmark");
            }
        }
        const auto host_ms = milliseconds(start);
        const auto utilization = static_cast<double>(vm.resident()) / static_cast<double>(vm.frames());
        report({"paging", replacement_name(policy), std::nullopt, vm.stats(), utilization, std::nullopt, host_ms});
        vm.clear(space);
    }
}

void synchronization() {
    for (const auto locked : {false, true}) {
        Config config;
        config.quantum = 1;
        Kernel kernel(config, nullptr, storage);
        const auto* program = locked ? "multithreaded_counter" : "counter_race";
        kernel.add_source(program, read_program_source(program));
        const auto start = Clock::now();
        const auto pid = kernel.spawn(program);
        kernel.run();
        const auto host_ms = milliseconds(start);
        const auto& p = kernel.process(pid);
        const auto result = kernel.thread(p.threads.front()).context.registers[6];
        if (p.state != State::Terminated || result != (locked ? 2 : 1)) {
            throw std::logic_error("unexpected counter benchmark result");
        }
        report({"synchronization", locked ? "mutex" : "unlocked", kernel.metrics(),
                std::nullopt, 0, result, host_ms});
        kernel.shutdown();
    }
}
} // namespace

int main() try {
    std::cout << std::fixed << std::setprecision(6)
              << "suite,policy,waiting_ticks,turnaround_ticks,response_ticks,throughput_jobs_per_tick,"
                 "cpu_utilization,context_switches,page_faults,page_replacements,swap_reads,swap_writes,"
                 "ram_utilization,final_counter,host_ms\n";
    scheduling();
    paging();
    synchronization();
} catch (const std::exception& error) {
    std::cerr << "Benchmark error " << minios::printable(error.what()) << '\n';
    return 1;
}
