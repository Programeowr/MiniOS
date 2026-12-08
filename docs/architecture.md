# Architecture

MiniOS models one CPU and a deterministic clock. The host shell controls the simulation. Guest programs cross the kernel boundary through traps. Each instruction is decoded by the C++ interpreter. Its code is immutable, while registers, data and stacks are machine state managed by the simulator.

| Module | Responsibility |
| --- | --- |
| `machine` | Assembly loader, CPU context, instruction interpreter and physical RAM |
| `kernel`, `processes`, `threads` | System lifecycle, resource ownership, PCBs, TCBs and validated state transitions |
| `scheduler`, `interrupts` | Ready selection, waiting, context switches, simulated time and ordered interrupt delivery |
| `synchronization` | Simulated ownership, FIFO waiters, condition waits and deadlock inspection |
| `memory` | Address spaces, page tables, replacement, TLB and swap |
| `filesystem` | Confined host handles, block device, persistent filesystem and open-file references |
| `syscall`, `ipc` | Guest ABI, argument validation, asynchronous completion and communication |
| `shell` | Operator commands and formatted diagnostics |

## Implementation checklist

- [x] Phase 1. Build the interpreter, RAM, basic kernel and shell. Compile and test instruction execution and access checks.
- [x] Phase 2. Add PCBs, FCFS, RR, timer interrupts and metrics. Compile and test known schedules.
- [x] Phase 3. Add TCBs, shared address spaces and synchronization. Compile and test blocking and concurrent workloads.
- [x] Phase 4. Add the guest ABI, loader, process lifecycle calls and exception handling. Compile and test guest programs.
- [x] Phase 5. Add demand paging, replacement, swap and TLB. Compile and test memory isolation and replacement traces.
- [x] Phase 6. Add persistent directories, files and descriptor I/O. Compile and test persistence, confinement and capacity failures.
- [x] Phase 7. Add remaining policies, IPC, deadlock inspection and benchmarks. Compile and run the full suite.

## Execution and scheduling

The kernel holds a PCB for each process and a TCB for each simulated thread. Threads in one process share the immutable program and virtual address space. Each TCB holds a separate register context and guarded stack. The ready queue preserves enqueue order for ties. Waiters carry a reason, object, and enqueue sequence. Termination detaches waiters and closes resources before the process becomes eligible for reclamation. A retained child consumes a PCB slot until its parent joins or exits.

Each tick accounts for one instruction attempt or idle time. The core dispatches due events deterministically in timestamp and insertion order. Asynchronous timer, disk and wake events can be masked. Synchronous system calls, software interrupts, page faults, and CPU exceptions enter kernel mode immediately and restore the previous CPU mode on return.

FCFS and SJF run until the thread blocks, yields or exits. RR rotates when a time slice expires and another thread is ready. SRTF compares estimated remaining work, calculated as the supplied estimate minus consumed CPU ticks, with a floor of one tick. Priority is preemptive with an extra point per aging interval spent ready. MLFQ has three levels with quanta of `q`, `2q`, and `4q`. Threads move down after consuming a quantum and return to the top at periodic global boosts. Blocks and voluntary yields start a fresh slice at the thread's current level. Scheduler changes require an idle system.

Waiting time counts ticks a process has runnable threads while another context owns the CPU. Turnaround runs from arrival to termination. Response runs from arrival to first dispatch and is recorded as zero for a process terminated before its first instruction. A context switch is counted on first dispatch, on dispatch after idle, and when the executing thread changes. The Gantt chart includes idle intervals.

## Memory and storage

The address space starts with an unmapped low page, followed by a data range and guarded per-thread stack ranges. IPC can map individual shared pages in a separate window. The CPU's code remains in the immutable interpreter program. Page tables keep mapping permissions, residency, dirty and reference state. The TLB uses cyclic replacement and flushes on dispatch, with targeted invalidation on eviction or unmap.

Clean pages can be recreated from their initial bytes or prior swap slot. Dirty pages are written to the image's swap region on eviction. With a full swap region, replacement considers resident pages that can still be evicted. A fault that cannot acquire a usable frame reports exhaustion.

The first disk block identifies the image and geometry. Two metadata banks hold a superblock revision, checksummed payload, allocation bitmap, and inode records. Inodes contain parent identifiers, names, sizes, and ordered data blocks. Writes use free data blocks, flush data and the next metadata payload, then publish its revision header. A failed capacity check leaves the previous revision reachable. Mount selects the newest valid bank, and a failed commit freezes further mutation in that session. The reserved swap region sits beyond the filesystem's data blocks.

## Isolation and operating limits

Linux and WSL2 use ordinary unprivileged processes. The interpreter runs a fixed instruction set and each guest syscall targets simulator objects. Host program files enter the kernel catalog only through the operator loader. Guest console input comes from the operator's `input` command. Console output escapes control bytes other than line feeds and tabs and has a one MiB budget per session.

The compiled project path anchors storage. MiniOS opens directory components with `O_NOFOLLOW`, checks the image as a regular file through an inert descriptor before opening it for I/O, rejects hard links, and takes an exclusive image lock. Regular simulated files resolve only inside the virtual root. Image offsets are checked against the configured capacity. The startup options cap RAM, disk geometry, process and thread tables, the TLB, and total ticks. Additional fixed bounds cover program size, transfer length, synchronization objects, and IPC buffers.

Normal shutdown, console EOF, SIGINT, and SIGTERM release kernel resources and flush storage. Filesystem commit ordering handles an interrupted simulator write with the guarantees provided by the underlying filesystem and device flush. Host processes with write access to the project directory remain part of the trusted environment.

## Known limitations and future improvements

- The single CPU accounts in interpreter ticks. Disk payload transfer and swap are synchronous within a kernel operation. Disk completion events model latency after the operation. A future version could model a queued device and suspend threads during page-in.
- The filesystem has bounded inode and metadata tables. A copy-on-write update needs free blocks while the old revision remains active. Guest paths are ASCII, and deletion of an open inode returns a busy error.
- IPC keys support cooperative guests in one kernel session. A future extension could give channel handles explicit transfer and access controls.
- Deadlock inspection follows mutex and spinlock ownership and thread-join edges. Semaphore, condition, process-join and IPC protocols can also stall and require protocol-level analysis.
- The assembler, CPU, and filesystem are teaching models. Future extensions could add a richer ISA, executable segments, and multiple simulated cores.
