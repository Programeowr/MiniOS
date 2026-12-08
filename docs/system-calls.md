# System call ABI

Before `SYSCALL`, set `r0` to the call number and `r1` onward to the arguments in the listed order. Returned values appear in `r0`. The kernel preserves the other registers and resumes a blocked thread after its result is available. Memory arguments are virtual byte addresses in the calling process. Path and name lengths count the actual bytes, excluding the assembler's zero terminator.

| ID | Call and arguments | Result or effect |
| --- | --- | --- |
| 1 | `Exit(status)` | Terminates the process and its threads. |
| 2 | `Exec(name_ptr, name_len, estimate, priority)` | Creates a child from the catalog and returns its PID. Estimate 0 uses 16 ticks. Priority ranges from 0 to 1000. |
| 3 | `Join(pid)` | Waits for a child or obtains its retained exit status. Reaps the child relationship. |
| 4 | `Yield()` | Requeues the calling thread and returns 0. |
| 5 | `Sleep(ticks)` | Waits for a simulated wake event. Zero ticks yields. |
| 6 | `GetPID()` | Returns the caller's PID. |
| 7 | `CreateThread(entry_pc, argument)` | Returns a TID. The new thread begins at `entry_pc` with `argument` in its `r1`. |
| 8 | `JoinThread(tid)` | Waits for a same-process thread and returns its status. |
| 9 | `Open(path_ptr, path_len, mode)` | Returns a descriptor. Modes 1, 2, and 3 mean read, write, and both. Mode 0 means both. |
| 10 | `Read(fd, dst, count)` | Returns bytes read. Descriptor 0 reads from the simulated console. |
| 11 | `Write(fd, src, count)` | Returns bytes written. Descriptors 1 and 2 write to the simulated console. |
| 12 | `Close(fd)` | Closes a file or pipe descriptor and returns 0. |
| 13 | `Create(path_ptr, path_len)` | Creates an empty file and returns 0. |
| 14 | `Delete(path_ptr, path_len)` | Deletes a closed file and returns 0. |
| 15 | `Seek(fd, displacement, origin)` | Returns the new file offset. Origin 0 is start, 1 is current position, and 2 is end. |
| 16, 17 | `MutexLock(id)`, `MutexUnlock(id)` | Acquires or releases a process-local mutex. |
| 18, 19 | `SemaphoreWait(id)`, `SemaphoreSignal(id)` | Takes or returns a permit. |
| 20 | `SemaphoreInit(id, initial, maximum)` | Creates a process-local semaphore. A maximum of 1 gives a binary semaphore. |
| 21 | `ConditionWait(condition, mutex)` | Releases the held mutex atomically with blocking. Reacquires the mutex before returning. |
| 22, 23 | `ConditionSignal(condition)`, `ConditionBroadcast(condition)` | Makes one or all condition waiters eligible to reacquire their mutexes. |
| 24, 25 | `SpinLock(id)`, `SpinUnlock(id)` | Acquires or releases a test-and-set lock. A contender parks on this single CPU. |
| 26 | `ThreadExit(status)` | Terminates the calling thread. The process ends when its last thread exits. |
| 27 | `PrintInt(value)` | Prints a signed decimal integer and a newline. |
| 28 | `PipeOpen(key, flags)` | Opens a pipe endpoint as a descriptor. Bits 1, 2, and 4 request read, write, and create. |
| 29 | `QueueOpen(key, create)` | Attaches to a message queue and returns its key. Create is 0 or 1. |
| 30 | `QueueSend(key, src, length)` | Sends a complete message and returns the byte count. |
| 31 | `QueueReceive(key, dst, capacity)` | Receives one complete message and returns its size. |
| 32 | `QueueClose(key)` | Detaches from the queue. |
| 33 | `SharedMap(key, slot, create)` | Maps one shared page read/write and returns its virtual address. Slots range from 0 to 15. |
| 34 | `SharedUnmap(slot)` | Unmaps the shared page in the given slot. |
| 35 | `GetPPID()` | Returns the parent PID. Returns 0 for a process started by the operator or whose parent has exited. |
| 36 | `GetTID()` | Returns the calling thread's TID. For a thread started by `CreateThread`, this matches the ID returned to its creator. |
| 37 | `GetTicks()` | Returns the global simulated tick at which this trap executes. It counts idle ticks and starts at zero when the simulator resets. |
| 38 | `Stat(path_ptr, path_len, dst)` | Writes two little-endian 32-bit words to `dst` and returns 0. The first word is the type (0 for a file, 1 for a directory). The second is the byte size, which is 0 for directories. |
| 39 | `ReadDir(path_ptr, path_len, index, dst, capacity)` | Copies one entry name to `dst` and returns its byte count. Returns 0 when the index reaches or passes the end of the directory. |

Paths are limited to 256 bytes. One read or write transfers up to 4096 bytes. Regular file I/O first performs the validated operation, then blocks until the disk completion event. File descriptors start at 3 and each process has a 32-entry table. An open file keeps its inode across a rename. Seeking beyond EOF and then writing zero-fills the intervening gap.

Guest paths resolve from the virtual root `/`. `Stat` and `ReadDir` look up metadata by path. For `Stat`, reserve eight writable bytes with `.zero info 8` so the guest can `LOAD` both words.

Start `ReadDir` at index 0 and increment after each successful read. Each call uses the directory's current case-sensitive name order, so adding or removing entries can shift later indices. A 48-byte buffer fits any name. The call writes exactly the returned number of bytes. Guests that need a NUL-terminated string can reserve an extra byte and append zero. An undersized buffer returns `-90` before copying. A negative index or a capacity outside 0 through 4096 returns `-22`. Listing a regular file returns `-20`.

Pipes hold up to 256 bytes. A full pipe parks writers, and a read parks while the pipe is empty and still has a writer. Reads return zero after writers close and the buffer drains. Writes fail with `-32` when no reader is present. Partial pipe transfers return the accepted byte count. Queues hold eight messages of up to 128 bytes. A full queue parks senders. A short receive buffer returns `-90` and leaves the message queued. IPC keys range from 1 to 4096. The last endpoint, attachment, or mapping releases the corresponding object.

Sync IDs range from 1 to 64 per process. Locks transfer ownership before waking a waiter. Condition predicates belong in the guest program and should be checked with the associated mutex held. A joining thread can consume a retained status, or the kernel delivers the status to all joiners already waiting.

Common failures include `-2` for a missing program, path or channel, `-9` for a bad descriptor or unattached queue, `-12` for resource exhaustion, `-13` for traversal above the virtual root, `-14` for an invalid user pointer, `-22` for a bad argument, `-28` for exhausted disk or object capacity, and `-38` for an unknown call. Join operations can also return a negative exit status supplied by the guest itself.
