#include "minios/shell.hpp"

#include "minios/host.hpp"
#include "minios/kernel.hpp"

#include <cerrno>
#include <csignal>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <system_error>

namespace minios {
namespace {

volatile std::sig_atomic_t interrupted = 0;
void stop(int) { interrupted = 1; }

void install_signals() {
    struct sigaction action {};
    action.sa_handler = stop;
    ::sigemptyset(&action.sa_mask);
    if (::sigaction(SIGINT, &action, nullptr) < 0 || ::sigaction(SIGTERM, &action, nullptr) < 0) {
        throw std::system_error(errno, std::generic_category(), "install shutdown signals");
    }
}

std::string argument(std::istream& input, const char* description) {
    std::string value;
    if (!(input >> std::quoted(value)) || value.empty()) {
        throw std::invalid_argument(std::string("expected ") + description);
    }
    return value;
}
Tick nonnegative(std::string_view text) {
    const auto value = parse_word(text);
    if (value < 0) throw std::invalid_argument("expected a nonnegative number");
    return static_cast<Tick>(value);
}
Tick optional_count(std::istream& input, Tick fallback) {
    std::string word;
    return input >> word ? nonnegative(word) : fallback;
}
std::string rest(std::istream& input) {
    std::string text;
    std::getline(input >> std::ws, text);
    return text;
}

bool read_command(std::string& line) {
    constexpr std::size_t max_line = 8192;
    line.clear();
    bool long_line = false;
    while (!interrupted) {
        const int ch = std::cin.get();
        if (ch == '\n' || ch == std::char_traits<char>::eof()) {
            if (long_line) throw std::invalid_argument("console line exceeds 8192 bytes");
            return ch == '\n' || !line.empty();
        }
        if (line.size() < max_line) line.push_back(static_cast<char>(ch));
        else long_line = true;
    }
    return false;
}

void help() {
    std::cout <<
        "load <program> | run <program> [estimate] [priority] | go [ticks] | tick <count> | step\n"
        "ps | threads | kill <pid> | suspend <pid> | resume <pid> | input <text>\n"
        "scheduler | scheduler set <policy> | scheduler quantum <ticks> | stats | gantt | top\n"
        "memory | pages <pid> | tlb | interrupts [mask|unmask timer|disk|wake] | deadlocks\n"
        "ls [path] | pwd | cd <dir> | mkdir <dir> | rmdir <dir> | touch <file>\n"
        "cat <file> | write <file> <text> | rm <file> | mv <old> <new> | disk | format\n"
        "trace on|off | reset | shutdown\n";
}

void usage() {
    std::cout <<
        "minios [--scheduler fcfs|rr|sjf|srtf|priority|mlfq] [--replacement fifo|lru|clock]\n"
        "       [--storage .minios-<name>] [--ram bytes] [--page-size bytes]\n"
        "       [--data-pages count] [--stack-pages count] [--processes count] [--threads count]\n"
        "       [--disk-blocks count] [--block-size bytes] [--swap-pages count] [--tlb count]\n"
        "       [--quantum ticks] [--aging ticks] [--io-latency ticks] [--max-ticks ticks]\n";
}

bool set_number(Config& config, std::string_view key, std::string_view text) {
    struct SizeOption { std::string_view name; std::size_t Config::* field; };
    constexpr SizeOption sizes[]{
        {"--ram", &Config::ram}, {"--page-size", &Config::page_size},
        {"--data-pages", &Config::data_pages}, {"--stack-pages", &Config::stack_pages},
        {"--processes", &Config::processes}, {"--threads", &Config::threads},
        {"--disk-blocks", &Config::disk_blocks}, {"--block-size", &Config::block_size},
        {"--swap-pages", &Config::swap_pages}, {"--tlb", &Config::tlb_entries}
    };
    for (const auto& entry : sizes) {
        if (key == entry.name) {
            config.*entry.field = static_cast<std::size_t>(nonnegative(text));
            return true;
        }
    }
    struct TimeOption { std::string_view name; Tick Config::* field; };
    constexpr TimeOption times[]{
        {"--quantum", &Config::quantum}, {"--aging", &Config::aging},
        {"--io-latency", &Config::io_latency}, {"--max-ticks", &Config::max_ticks}
    };
    for (const auto& entry : times) {
        if (key == entry.name) {
            config.*entry.field = nonnegative(text);
            return true;
        }
    }
    return false;
}

class Shell {
public:
    Shell(Config config, std::string storage)
        : storage_(std::move(storage)), kernel_(std::make_unique<Kernel>(config, &std::cout, storage_)) {}
    int run();
private:
    void command(std::string_view name, std::istream& args);
    void file_command(std::string_view name, std::istream& args);
    void schedule(std::istream& args);
    void interrupts(std::istream& args);
    void stats() const;
    void processes() const;
    void threads() const;
    void memory(std::string_view name, std::istream& args) const;
    void cat(const std::string& path);
    void advance(Tick count, bool until_quiet);
    Word pid(std::istream& args) const;
    std::string path(std::istream& args) const {
        return Filesystem::absolute(argument(args, "a virtual path"), cwd_);
    }

    std::string storage_;
    std::unique_ptr<Kernel> kernel_;
    std::string cwd_ = "/";
    bool tracing_ = false;
};

Word Shell::pid(std::istream& args) const {
    const auto id = parse_word(argument(args, "a PID"));
    if (!kernel_->processes().count(id)) throw std::invalid_argument("unknown PID");
    return id;
}

void Shell::advance(Tick count, bool until_quiet) {
    const auto before = kernel_->now();
    while (!interrupted && kernel_->now() - before < count &&
           (!until_quiet || kernel_->can_progress()) && kernel_->step()) {}
    std::cout << "Ran " << kernel_->now() - before << " ticks, clock " << kernel_->now() << '\n';
    if (kernel_->now() >= kernel_->config().max_ticks) std::cout << "Execution limit reached\n";
    else if (until_quiet && kernel_->has_active() && !kernel_->can_progress()) {
        std::cout << "No runnable threads or pending completions\n";
    }
}

void Shell::processes() const {
    std::cout << "PID PPID STATE CPU WAIT PRIORITY ESTIMATE EXIT NAME\n";
    for (const auto& [id, p] : kernel_->processes()) {
        std::cout << id << ' ' << p.parent << ' ' << state_name(p.state) << ' ' << p.cpu << ' '
                  << p.waiting << ' ' << p.priority << ' ' << p.estimate << ' ';
        if (p.state == State::Terminated) std::cout << p.status;
        else std::cout << '-';
        std::cout << ' ' << p.name << '\n';
    }
}
void Shell::threads() const {
    std::cout << "TID PID STATE PC SP CPU LEVEL REGISTERS R0-R7\n";
    for (const auto& [id, t] : kernel_->threads()) {
        std::cout << id << ' ' << t.pid << ' ' << state_name(t.state) << ' ' << t.context.pc << ' '
                  << t.context.sp << ' ' << t.cpu << ' ' << t.queue_level;
        for (const auto r : t.context.registers) std::cout << ' ' << r;
        std::cout << '\n';
    }
}
void Shell::stats() const {
    const auto m = kernel_->metrics();
    std::cout << std::fixed << std::setprecision(3) <<
        "Ticks " << kernel_->now() << ", completed " << m.completed << ", context switches " << m.switches << '\n' <<
        "Mean wait " << m.wait << ", turnaround " << m.turnaround << ", response " << m.response << " ticks\n" <<
        "CPU utilization " << 100 * m.utilization << "%, throughput " << m.throughput << " processes/tick\n";
}
void Shell::schedule(std::istream& args) {
    std::string action;
    if (args >> action) {
        if (action == "set") kernel_->set_policy(parse_policy(argument(args, "a scheduler policy")));
        else if (action == "quantum") kernel_->set_quantum(nonnegative(argument(args, "tick count")));
        else throw std::invalid_argument("expected scheduler set or scheduler quantum");
    }
    std::cout << policy_name(kernel_->config().policy) << ", quantum " << kernel_->config().quantum << '\n';
}
void Shell::interrupts(std::istream& args) {
    std::string action;
    auto& controller = kernel_->interrupts();
    if (args >> action) {
        if (action != "mask" && action != "unmask") throw std::invalid_argument("expected mask or unmask");
        const auto type = argument(args, "an interrupt type");
        if (type == "timer") controller.mask(InterruptType::Timer, action == "mask");
        else if (type == "disk") controller.mask(InterruptType::Disk, action == "mask");
        else if (type == "wake") controller.mask(InterruptType::Wake, action == "mask");
        else throw std::invalid_argument("expected timer, disk or wake");
    }
    for (std::size_t i = 0; i < interrupt_count; ++i) {
        const auto type = static_cast<InterruptType>(i);
        std::cout << interrupt_name(type) << ' ' << controller.delivered()[i];
        if (controller.masked(type)) std::cout << " MASKED";
        std::cout << '\n';
    }
    std::cout << "Pending " << controller.pending() << '\n';
}

void Shell::memory(std::string_view name, std::istream& args) const {
    const auto& vm = kernel_->memory();
    const auto& m = vm.stats();
    if (name == "pages") {
        std::cout << "VPN FRAME SWAP PROTECTION DIRTY REFERENCED\n";
        for (const auto& [vpn, mapping] : kernel_->process(pid(args)).space.pages) {
            const auto& p = *mapping.page;
            std::cout << vpn << ' ' << (p.frame ? std::to_string(*p.frame) : "-") << ' '
                      << (p.swap ? std::to_string(*p.swap) : "-") << ' ' << (mapping.writable ? "RW" : "R")
                      << ' ' << p.dirty << ' ' << p.referenced << '\n';
        }
    } else if (name == "tlb") {
        const auto total = m.tlb_hits + m.tlb_misses;
        const auto rate = total ? 100.0 * static_cast<double>(m.tlb_hits) / static_cast<double>(total) : 0.0;
        std::cout << "TLB capacity " << vm.tlb().size() << ", hits " << m.tlb_hits << ", misses "
                  << m.tlb_misses << ", hit rate " << rate << "%\n";
        for (const auto& entry : vm.tlb()) {
            if (entry) std::cout << "PID " << entry->pid << " VPN " << entry->page << " frame " << entry->frame << '\n';
        }
    } else {
        std::cout << "RAM " << kernel_->config().ram << " bytes (" << vm.resident() << '/' << vm.frames()
                  << " frames resident), replacement " << replacement_name(kernel_->config().replacement) << '\n'
                  << "Faults " << m.faults << ", hits " << m.hits << ", replacements " << m.replacements
                  << ", swap reads " << m.swap_reads << ", writes " << m.swap_writes << ", slots in use "
                  << vm.used_swap() << '\n';
    }
}

void Shell::cat(const std::string& path_name) {
    auto& fs = kernel_->filesystem();
    const auto file = fs.open(path_name);
    std::size_t offset = 0;
    std::uint8_t last = '\n';
    try {
        while (!interrupted) {
            const auto bytes = fs.read(file, offset, max_transfer);
            if (bytes.empty()) break;
            std::cout << printable(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
            offset += bytes.size();
            last = bytes.back();
        }
    } catch (...) {
        fs.close(file);
        throw;
    }
    fs.close(file);
    if (last != '\n') std::cout << '\n';
}

void Shell::file_command(std::string_view name, std::istream& args) {
    auto& fs = kernel_->filesystem();
    if (name == "pwd") std::cout << cwd_ << '\n';
    else if (name == "ls") {
        const auto directory = args >> std::ws && args.peek() != std::char_traits<char>::eof() ? path(args) : cwd_;
        for (const auto& entry : fs.list(directory)) {
            std::cout << entry.name;
            if (entry.directory) std::cout << '/';
            else std::cout << ' ' << entry.size;
            std::cout << '\n';
        }
    } else if (name == "cd") {
        auto destination = path(args);
        if (!fs.is_directory(destination)) throw std::invalid_argument("expected a virtual directory");
        cwd_ = std::move(destination);
    } else if (name == "mkdir" || name == "touch") fs.create(path(args), name == "mkdir");
    else if (name == "rm" || name == "rmdir") {
        const auto target = path(args);
        fs.remove(target, name == "rmdir");
        if (cwd_ == target) cwd_ = "/";
    } else if (name == "mv") {
        const auto from = path(args);
        const auto to = path(args);
        fs.rename(from, to);
        if (cwd_ == from || cwd_.compare(0, from.size() + 1, from + '/') == 0) cwd_ = to + cwd_.substr(from.size());
    } else if (name == "cat") cat(path(args));
    else if (name == "write") {
        const auto destination = path(args);
        const auto text = rest(args);
        fs.put(destination, Bytes(text.begin(), text.end()));
    } else if (name == "disk") {
        const auto& disk = kernel_->disk();
        std::cout << storage_ << "/disk.img, " << disk.blocks() << " blocks of " << disk.block_size()
                  << " bytes, " << fs.free_blocks() << '/' << fs.data_blocks() << " file data blocks free\n";
    } else if (name == "format") {
        if (kernel_->has_active()) throw std::logic_error("formatting requires an idle system");
        fs.format();
        cwd_ = "/";
        std::cout << "Formatted virtual disk\n";
    } else throw std::invalid_argument("unknown command. Type help for commands");
}

void Shell::command(std::string_view name, std::istream& args) {
    if (name == "help") help();
    else if (name == "load" || name == "run") {
        auto program = argument(args, "a program name");
        if (program.size() > 4 && program.substr(program.size() - 4) == ".asm") program.resize(program.size() - 4);
        if (name == "load" || !kernel_->has_program(program)) {
            kernel_->add_source(program, read_program_source(program));
        }
        if (name == "run") {
            const auto estimate = optional_count(args, 16);
            const auto priority = static_cast<Word>(optional_count(args, 0));
            const auto id = kernel_->spawn(program, 0, estimate, priority);
            std::cout << "PID " << id << '\n';
        }
    } else if (name == "ps") processes();
    else if (name == "threads") threads();
    else if (name == "kill") kernel_->kill(pid(args));
    else if (name == "suspend") kernel_->suspend(pid(args));
    else if (name == "resume") kernel_->resume(pid(args));
    else if (name == "scheduler") schedule(args);
    else if (name == "stats") stats();
    else if (name == "top") { stats(); processes(); }
    else if (name == "gantt") {
        for (const auto& span : kernel_->gantt()) {
            std::cout << '[' << span.start << ',' << span.end << ") ";
            if (span.tid) std::cout << "TID " << span.tid;
            else std::cout << "idle";
            std::cout << '\n';
        }
    } else if (name == "memory" || name == "pages" || name == "tlb") memory(name, args);
    else if (name == "interrupts") interrupts(args);
    else if (name == "deadlocks") {
        const auto cycles = kernel_->deadlocks();
        if (cycles.empty()) std::cout << "No wait-for cycles\n";
        for (const auto& cycle : cycles) {
            for (const auto id : cycle) std::cout << "TID " << id << " -> ";
            std::cout << "TID " << cycle.front() << '\n';
        }
    } else if (name == "input") kernel_->feed_console(rest(args) + '\n');
    else if (name == "tick") advance(nonnegative(argument(args, "tick count")), false);
    else if (name == "step") advance(1, false);
    else if (name == "go") advance(optional_count(args, kernel_->config().max_ticks), true);
    else if (name == "trace") {
        const auto mode = argument(args, "on or off");
        if (mode != "on" && mode != "off") throw std::invalid_argument("expected trace on or trace off");
        tracing_ = mode == "on";
        kernel_->trace(tracing_);
    } else if (name == "reset") {
        const auto config = kernel_->config();
        kernel_->shutdown();
        kernel_.reset();
        kernel_ = std::make_unique<Kernel>(config, &std::cout, storage_);
        kernel_->trace(tracing_);
        cwd_ = "/";
        std::cout << "Simulation reset\n";
    } else file_command(name, args);
}

int Shell::run() {
    while (!interrupted && kernel_) {
        std::cout << "MiniOS> " << std::flush;
        try {
            std::string line;
            if (!read_command(line) || interrupted) break;
            std::istringstream input(line);
            std::string name;
            if (!(input >> name)) continue;
            if (name == "shutdown") break;
            command(name, input);
        } catch (const std::exception& error) {
            std::cout << "Error " << printable(error.what()) << '\n';
            if (!kernel_) return 1;
        }
    }
    kernel_->shutdown();
    return 0;
}
} // namespace

int run_shell(int argc, char** argv) {
    Config config;
    std::string storage = ".minios";
    for (int i = 1; i < argc; ++i) {
        const std::string_view key = argv[i];
        if (key == "--help") { usage(); return 0; }
        if (i + 1 == argc) throw std::invalid_argument("missing option value");
        const std::string_view value = argv[++i];
        if (key == "--storage") storage = value;
        else if (key == "--scheduler") config.policy = parse_policy(value);
        else if (key == "--replacement") config.replacement = parse_replacement(value);
        else if (!set_number(config, key, value)) throw std::invalid_argument("unknown startup option");
    }
    config.validate();
    install_signals();
    return Shell(config, std::move(storage)).run();
}

} // namespace minios
