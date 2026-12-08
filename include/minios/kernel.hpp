#pragma once
#include "minios/filesystem.hpp"
#include "minios/interrupts.hpp"
#include "minios/ipc.hpp"
#include "minios/scheduler.hpp"
#include "minios/syscall.hpp"

#include <iosfwd>

namespace minios {

std::string printable(std::string_view input);

class Kernel {
public:
    explicit Kernel(Config config = {}, std::ostream* output = nullptr, std::string_view storage = ".minios");
    ~Kernel();
    Kernel(const Kernel&) = delete;
    Kernel& operator=(const Kernel&) = delete;

    void add_program(std::string name, Program program);
    void add_source(std::string name, std::string_view source);
    bool has_program(std::string_view name) const;
    Word spawn(std::string_view name, Word parent = 0, Tick estimate = 16, Word priority = 0);
    void kill(Word pid, Word status = -9);
    void suspend(Word pid);
    void resume(Word pid);
    void shutdown();
    bool step();
    bool can_progress() const;
    bool has_active() const;
    Tick run(Tick budget = 2000000);
    void feed_console(std::string_view input);
    Tick now() const { return now_; }

    const Config& config() const { return config_; }
    void set_policy(Policy policy);
    void set_quantum(Tick quantum);
    void trace(bool enabled) { tracing_ = enabled; }
    const auto& processes() const { return processes_; }
    const auto& threads() const { return threads_; }
    const Process& process(Word pid) const { return processes_.at(pid); }
    const Thread& thread(Word tid) const { return threads_.at(tid); }
    Metrics metrics() const { return scheduler_.metrics(now_); }
    const auto& gantt() const { return scheduler_.gantt(); }
    InterruptController& interrupts() { return interrupts_; }
    const VirtualMemory& memory() const { return memory_; }
    Filesystem& filesystem() { return filesystem_; }
    const VirtualDisk& disk() const { return disk_; }
    std::vector<std::vector<Word>> deadlocks() const;

private:
    void log(const std::string& message) const;
    void update_process(Process& process);
    void ready(Thread& thread);
    void deschedule(Thread& thread);
    void preempt();
    void dispatch();
    void prune();
    void execute(Thread& thread);
    Bus bus(Process& process, const Thread& thread);
    void check_user_access(const Process& process, Word address, std::size_t size, bool write) const;
    void install_handlers();
    void syscall(Thread& thread);
    void dispatch_call(Thread& thread, Call call);
    Word free_descriptor(const Process& process) const;
    Word file_open(Thread& thread, Word address, Word length, Word access);
    Word close_descriptor(Process& process, Word fd);
    Word seek(Thread& thread, Word fd, Word distance, Word whence);
    Word file_stat(Thread& thread, Word path, Word length, Word address);
    Word read_directory(Thread& thread, Word path, Word length, Word index, Word address, Word capacity);
    Word transfer(Thread& thread, Word fd, Word address, Word count, bool write);
    static bool valid_ipc_key(Word key);
    Word copy_to_guest(Thread& thread, Word address, const Bytes& bytes);
    Word pipe_open(Process& process, Word key, Word flags);
    void pipe_close(Process& process, Word fd, Descriptor descriptor);
    Word pipe_transfer(Thread& thread, Word fd, Word key, Word address, std::size_t size, bool write);
    std::optional<Word> pipe_receive(Thread& thread, Pipe& pipe, Word address, std::size_t size);
    void service_pipe(Word key);
    Word queue_open(Process& process, Word key, Word create);
    Word queue_close(Process& process, Word key);
    Word queue_transfer(Thread& thread, Word key, Word address, Word count, bool write);
    Word receive_message(Thread& thread, MessageQueue& queue, Word address, std::size_t size);
    void service_queue(Word key);
    Word shared_map(Process& process, Word key, Word slot, Word create);
    Word shared_unmap(Process& process, Word slot);
    Word join_process(Thread& thread, Word pid);
    Word console_read(Thread& thread, Word address, std::size_t count, bool allow_block);
    Word console_write(Thread& thread, Word address, std::size_t count);
    Word emit_console(std::string_view text);
    std::string user_string(Thread& thread, Word address, Word length);
    Word create_thread(Process& process, Word entry, Word argument);
    Word join_thread(Thread& thread, Word target);
    void finish_thread(Thread& thread, Word status);
    void block(Thread& thread, Block wait);
    void wake(Thread& thread, Word result);
    Thread* waiter(Wait kind, Word object, Word pid = 0);
    Word lock(Thread& thread, Word id, bool spin);
    Word unlock(Thread& thread, Word id, bool spin);
    void release_locks(Thread& thread);
    Word semaphore_init(Thread& thread, Word id, Word count, Word maximum);
    Word semaphore(Thread& thread, Word id, bool signal);
    Word condition_wait(Thread& thread, Word condition, Word mutex);
    Word condition_notify(Thread& thread, Word condition, bool all);

    Config config_;
    std::ostream* output_;
    bool tracing_ = false;
    bool stopped_ = false;
    Tick now_ = 0;
    Tick wait_order_ = 0;
    std::string console_;
    std::size_t console_output_ = 0;
    Word current_ = 0, next_pid_ = 1, next_tid_ = 1;
    Cpu cpu_;
    InterruptController interrupts_;
    Scheduler scheduler_;
    VirtualDisk disk_;
    VirtualMemory memory_;
    Filesystem filesystem_;
    std::map<std::string, std::shared_ptr<const Program>, std::less<>> programs_;
    std::map<Word, Process> processes_;
    std::map<Word, Thread> threads_;
    std::map<Word, Pipe> pipes_;
    std::map<Word, MessageQueue> queues_;
    std::map<Word, std::weak_ptr<Page>> shared_;
};

} // namespace minios
