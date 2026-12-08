#pragma once
#include "minios/machine.hpp"

namespace minios {

enum class Call : Word {
    Exit = 1, Exec, Join, Yield, Sleep, GetPid, ThreadCreate, ThreadJoin,
    Open, Read, Write, Close, Create, Delete, Seek, MutexLock, MutexUnlock,
    SemaphoreWait, SemaphoreSignal, SemaphoreInit, ConditionWait, ConditionSignal,
    ConditionBroadcast, SpinLock, SpinUnlock, ThreadExit, PrintInt,
    PipeOpen, QueueOpen, QueueSend, QueueReceive, QueueClose, SharedMap, SharedUnmap,
    GetPpid, GetTid, GetTicks, Stat, ReadDir
};

const char* call_name(Word number);

} // namespace minios
