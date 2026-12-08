#include "minios/kernel.hpp"
#include "minios/syscall.hpp"

#include <system_error>

namespace minios {

const char* call_name(Word number) {
    constexpr const char* names[]{
        "UNKNOWN", "EXIT", "EXEC", "JOIN", "YIELD", "SLEEP", "GETPID", "THREAD_CREATE", "THREAD_JOIN",
        "OPEN", "READ", "WRITE", "CLOSE", "CREATE", "DELETE", "SEEK", "MUTEX_LOCK", "MUTEX_UNLOCK",
        "SEMAPHORE_WAIT", "SEMAPHORE_SIGNAL", "SEMAPHORE_INIT", "CONDITION_WAIT", "CONDITION_SIGNAL",
        "CONDITION_BROADCAST", "SPIN_LOCK", "SPIN_UNLOCK", "THREAD_EXIT", "PRINT_INT",
        "PIPE_OPEN", "QUEUE_OPEN", "QUEUE_SEND", "QUEUE_RECEIVE", "QUEUE_CLOSE", "SHARED_MAP", "SHARED_UNMAP",
        "GETPPID", "GETTID", "GET_TICKS", "STAT", "READ_DIR"
    };
    static_assert(std::size(names) == static_cast<std::size_t>(Call::ReadDir) + 1);
    if (number < 1 || static_cast<std::size_t>(number) >= std::size(names)) return names[0];
    return names[number];
}

void Kernel::syscall(Thread& t) {
    auto& r = t.context.registers;
    if (tracing_) log("TID " + std::to_string(t.id) + " invoked " + call_name(r[0]));
    try {
        dispatch_call(t, static_cast<Call>(r[0]));
    } catch (const MemoryError&) {
        r[0] = -14;
    } catch (const LimitError&) {
        r[0] = -12;
    } catch (const FileError& error) {
        r[0] = error.code;
    } catch (const std::system_error& error) {
        log(error.what());
        r[0] = -5;
    } catch (const std::invalid_argument&) {
        r[0] = -22;
    }
}

void Kernel::dispatch_call(Thread& t, Call call) {
    auto& r = t.context.registers;
    auto& p = processes_.at(t.pid);
    switch (call) {
    case Call::Exit: kill(t.pid, r[1]); break;
    case Call::Exec: {
        const auto name = user_string(t, r[1], r[2]);
        if (!has_program(name)) r[0] = -2;
        else if (r[3] < 0) r[0] = -22;
        else r[0] = spawn(name, p.id, r[3] ? static_cast<Tick>(r[3]) : 16, r[4]);
        break;
    }
    case Call::Join: r[0] = join_process(t, r[1]); break;
    case Call::Yield: r[0] = 0; deschedule(t); break;
    case Call::Sleep:
        if (r[1] < 0 || static_cast<Tick>(r[1]) > config_.max_ticks) {
            r[0] = -22;
        } else if (r[1] == 0) {
            r[0] = 0;
            deschedule(t);
        } else {
            interrupts_.post(now_ + static_cast<Tick>(r[1]), {InterruptType::Wake, t.id});
            block(t, {Wait::Sleep});
        }
        break;
    case Call::GetPid: r[0] = p.id; break;
    case Call::GetPpid: r[0] = p.parent; break;
    case Call::GetTid: r[0] = t.id; break;
    case Call::GetTicks: r[0] = static_cast<Word>(now_); break;
    case Call::Open: r[0] = file_open(t, r[1], r[2], r[3]); break;
    case Call::Close: r[0] = close_descriptor(p, r[1]); break;
    case Call::Create: filesystem_.create(user_string(t, r[1], r[2])); r[0] = 0; break;
    case Call::Delete: filesystem_.remove(user_string(t, r[1], r[2])); r[0] = 0; break;
    case Call::Seek: r[0] = seek(t, r[1], r[2], r[3]); break;
    case Call::Stat: r[0] = file_stat(t, r[1], r[2], r[3]); break;
    case Call::ReadDir: r[0] = read_directory(t, r[1], r[2], r[3], r[4], r[5]); break;
    case Call::PipeOpen: r[0] = pipe_open(p, r[1], r[2]); break;
    case Call::QueueOpen: r[0] = queue_open(p, r[1], r[2]); break;
    case Call::QueueClose: r[0] = queue_close(p, r[1]); break;
    case Call::QueueSend:
    case Call::QueueReceive: r[0] = queue_transfer(t, r[1], r[2], r[3], call == Call::QueueSend); break;
    case Call::SharedMap: r[0] = shared_map(p, r[1], r[2], r[3]); break;
    case Call::SharedUnmap: r[0] = shared_unmap(p, r[1]); break;
    case Call::Read:
    case Call::Write:
        r[0] = transfer(t, r[1], r[2], r[3], call == Call::Write);
        break;
    case Call::PrintInt:
        r[0] = emit_console(std::to_string(r[1]) + '\n');
        break;
    case Call::ThreadCreate: r[0] = create_thread(p, r[1], r[2]); break;
    case Call::ThreadJoin: r[0] = join_thread(t, r[1]); break;
    case Call::ThreadExit: finish_thread(t, r[1]); break;
    case Call::MutexLock: r[0] = lock(t, r[1], false); break;
    case Call::MutexUnlock: r[0] = unlock(t, r[1], false); break;
    case Call::SpinLock: r[0] = lock(t, r[1], true); break;
    case Call::SpinUnlock: r[0] = unlock(t, r[1], true); break;
    case Call::SemaphoreInit: r[0] = semaphore_init(t, r[1], r[2], r[3]); break;
    case Call::SemaphoreWait: r[0] = semaphore(t, r[1], false); break;
    case Call::SemaphoreSignal: r[0] = semaphore(t, r[1], true); break;
    case Call::ConditionWait: r[0] = condition_wait(t, r[1], r[2]); break;
    case Call::ConditionSignal:
    case Call::ConditionBroadcast:
        r[0] = condition_notify(t, r[1], call == Call::ConditionBroadcast);
        break;
    default: r[0] = -38; break;
    }
}

} // namespace minios
