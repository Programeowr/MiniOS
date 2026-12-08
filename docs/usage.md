# MiniOS usage guide

## Build and run your first program

Use a regular Linux or WSL2 account with a C++17 compiler, CMake 3.16 or later, CTest, and a build tool such as GNU Make. On Windows, open PowerShell in this repository and enter Ubuntu with the following command. If you use another WSL distribution, substitute its name from `wsl -l -q`. If you already have a Linux terminal in the repository, start with the CMake commands.

```powershell
wsl --cd "$PWD" -d Ubuntu
```

In the **Linux terminal**, build MiniOS and open a practice disk. MiniOS creates `.minios-lab/disk.img` inside the repository on first use. Starting without `--storage` selects `.minios/disk.img`.

```sh
cmake -S . -B build
cmake --build build --parallel 2
./build/minios --storage .minios-lab
```

At **`MiniOS>`**, enter one command per line. This first session runs to completion and returns you to Linux.

```text
run hello
ps
go
ps
shutdown
```

`run hello` prints a PID and leaves the process ready. `go` advances the simulated CPU and prints `Hello from MiniOS!`. The second `ps` shows `TERMINATED` and exit status `0`.

Each walkthrough below starts in a fresh simulator session unless it says to resume one. Reopen it from Linux with `./build/minios --storage .minios-lab`. PIDs start at 1 on each launch. If you continue in the same session, use the PID printed by `run` wherever an example uses a number.

[Scheduling](#compare-schedulers) · [Virtual memory](#inspect-paging-and-the-tlb) · [Files](#work-with-persistent-files) · [Guest programs and system calls](#write-a-guest-program) · [Tests and benchmarks](#run-tests-and-benchmarks)

## Control execution

| Operator command | What it does |
| --- | --- |
| `help` | Lists the commands accepted at `MiniOS>`. |
| `load hello` | Assembles `programs/hello.asm` into the session's program catalog. Use `load` again after editing the source. |
| `run hello` | Loads the program if needed and queues a process. |
| `step` or `tick 10` | Advances one or ten simulated ticks, including idle ticks, up to the session limit. |
| `go` or `go 10` | Runs until the system has no runnable thread or deliverable work, or reaches the tick budget. |
| `ps` or `threads` | Shows process states and exit codes, or thread states, instruction positions, stacks and registers. |
| `suspend 1`, `resume 1`, `kill 1` | Pauses, resumes, or terminates the selected process. |
| `trace on` or `trace off` | Enables or disables per-tick instruction, trap and interrupt output. |
| `reset` | Ends current processes, clears the catalog and counters, and reopens the same disk with the current settings. |
| `shutdown` | Closes the simulator and flushes the disk. End of input (Ctrl+D in Linux) also closes it. |

To see the difference between a queued process and an executing one, step through the bundled arithmetic program. It prints `42`.

```text
run arithmetic
trace on
step
threads
trace off
go
```

## Compare schedulers

Queue two jobs under round robin and inspect the first twelve ticks before running them to completion.

```text
scheduler set rr
scheduler quantum 2
run cpu_work 2500 1
run arithmetic 7 4
go 12
gantt
go
stats
top
```

`gantt` shows which thread ran in each interval. `stats` reports mean wait, turnaround and response, CPU utilization, throughput and context switches. `top` adds the process table. The two programs print `42` and `125250`.

Use `scheduler` to see the current policy and quantum. To compare the same jobs, `reset`, choose a policy, and queue them again. Policy and quantum changes require all processes to have finished or been killed.

| Policy name | Selection rule |
| --- | --- |
| `fcfs`, `rr` | First come, first served, or round robin with a configurable quantum. |
| `sjf`, `srtf` | Shortest estimated job, or preemptive shortest estimated remaining time. |
| `priority` | Higher numeric priority runs first. Waiting increases effective priority. |
| `mlfq` | Three feedback queues with progressively longer time slices and periodic boosts. |

With `run <program> [estimate] [priority]` the defaults are 16 ticks and priority 0. The estimate guides scheduling. A program can run longer than its estimate.

## Run child processes and IPC

A guest's `Exec` looks up its child by name in the program catalog. Load each child before starting its parent.

```text
load child
run process_demo
go
load ipc_child
run ipc_demo
go
```

`process_demo` prints `23`, the exit status collected by `Join`. In `ipc_demo`, the child adds 35 to the shared value 7, signals the parent through a message queue, and writes to a pipe. The parent prints the pipe payload `via pipe` and the shared value `42`.

## Compare thread synchronization and inspect a deadlock

With a one-tick quantum both counter programs run the same two-worker increment. The first prints `1` because an update is lost. The mutex-protected version prints `2`.

```text
scheduler set rr
scheduler quantum 1
run counter_race
go
run multithreaded_counter
go
run deadlock
go
threads
deadlocks
kill 3
deadlocks
```

The deadlock example leaves two worker threads waiting on each other's mutexes. `deadlocks` prints their TID cycle. In this fresh session `deadlock` is the third process, so `kill 3` releases its resources. The second `deadlocks` reports `No wait-for cycles`. Other bundled thread exercises are `producer_consumer`, `readers_writers` and `dining_philosophers`. Run any one with `run <name>` and `go`.

## Inspect paging and the TLB

From Linux, launch a session with three 64-byte frames, two translation lookaside buffer (TLB) entries and Clock page replacement.

```sh
./build/minios --storage .minios-paging --ram 192 --page-size 64 --tlb 2 --replacement clock
```

At `MiniOS>`, stop partway through the workload to see the live page table.

```text
run vm_stress
go 30
pages 1
tlb
memory
go
memory
shutdown
```

`vm_stress` writes and rereads 32 pages and prints their sum, `528`. `pages 1` shows frame and swap mappings while the process owns them. The last `memory` shows cumulative faults, replacements and swap traffic after the process has released its pages. Relaunch with `--replacement fifo` or `--replacement lru` to try the other policies.

## Work with persistent files

In the practice session opened with `--storage .minios-lab`, create a new virtual directory named `/workshop`. Operator commands resolve relative paths from the directory shown by `pwd`. Guest file system calls resolve them from `/`.

```text
mkdir /workshop
cd /workshop
pwd
touch notes
write notes Hello from the virtual disk
mv notes notes.txt
ls
cat notes.txt
disk
shutdown
```

`write` creates a file or replaces its full contents with the rest of the line. Reopen the same image from Linux to check that the text survived shutdown.

```sh
./build/minios --storage .minios-lab
```

```text
cat /workshop/notes.txt
rm /workshop/notes.txt
rmdir /workshop
```

The final two commands remove the example file and its empty directory. **`format` erases the selected virtual filesystem** and requires an idle simulation. To start a separate disk, pass a fresh storage name such as `--storage .minios-lab2`.

## Observe disk interrupts

The guest `file_demo` writes, seeks and reads the virtual file `/guest`. Mask disk completions to see it block, then let the pending completion wake it.

```text
interrupts mask disk
run file_demo
go
threads
interrupts
interrupts unmask disk
go
cat /guest
```

The first `go` stops with a blocked thread. `interrupts` shows `disk` masked and a pending event. After unmasking, `go` finishes the program and `cat /guest` displays `inside`. `interrupts mask` and `interrupts unmask` also accept `timer` and `wake`. For a longer disk workload use `run io_work` and `go`.

## Send input to a guest

`guest_shell` is an assembly program that reads from the simulated console. Start it at the operator prompt, then pair each `input` with `go` so the guest gets CPU time to handle it.

```text
load hello
run guest_shell
go
input p
go
input t
go
input r
go
input q
go
```

`p` prints the guest PID, `t` prints the current simulated tick, `r` runs `hello` as a child and `q` exits the guest. `input h` followed by `go` prints the guest menu again. A waiting guest returns control to `MiniOS>` so you can supply input.

## Write a guest program

In your editor, save the following as `programs/show_ticks.asm`. Program names can contain up to 64 lowercase ASCII letters, digits or underscores. Guest instructions run in the interpreter. For a system call, put its number in `r0` and its arguments in `r1` onward. `SYSCALL` returns the result in `r0`.

```asm
MOV r0, 37
SYSCALL
MOV r1, r0
MOV r0, 27
SYSCALL
HALT
```

At the operator prompt, assemble and run it. Call 37 reads the simulated tick and call 27 prints it. In a fresh session this program prints `2`.

```text
load show_ticks
run show_ticks
go
```

Use `load show_ticks` after an edit to refresh the catalog. More examples, including `factorial` and `fibonacci`, are in the programs directory. [Bundled programs](../programs/) · [Guest instruction set](instructions.md) · [System call numbers, arguments and errors](system-calls.md)

## Configure a session

Run `./build/minios --help` in Linux for the option syntax. Supply the settings when launching the simulator.

| Startup options | Defaults | Meaning |
| --- | --- | --- |
| `--scheduler`, `--quantum`, `--aging` | `rr`, `4`, `16` | Scheduling policy, base slice in ticks, and priority-aging or MLFQ boost interval. |
| `--replacement`, `--tlb` | `clock`, `8` | Replacement policy and number of TLB entries. |
| `--ram`, `--page-size` | `1024`, `64` bytes | Simulated physical RAM and page size. RAM must hold a whole number of pages. |
| `--data-pages`, `--stack-pages` | `64`, `2` | Data pages per process and stack pages per thread. |
| `--processes`, `--threads` | `32`, `8` | System-wide process slots and thread slots per process. |
| `--storage`, `--disk-blocks`, `--block-size`, `--swap-pages` | `.minios`, `4096`, `256` bytes, `256` | Image directory, block count, block size and swap reservation in pages. |
| `--max-ticks`, `--io-latency` | `200000`, `3` | Total session tick budget and simulated disk-completion delay. |

Only one simulator can open an image at a time. If startup reports a lock error, close the session using that image or choose a different storage name. If it reports a geometry mismatch, reuse the original block count, block size, page size and swap reservation, or choose a fresh image.

When MiniOS reports `Execution limit reached`, use `reset` to start a fresh clock, or relaunch with a larger `--max-ticks`. If `go` reports `No runnable threads or pending completions`, inspect `threads`, `interrupts` and `deadlocks`. A console reader can resume after `input` and `go`. [Architecture, limits and isolation](architecture.md)

## Run tests and benchmarks

Run these from the repository root in Linux or WSL. The first command runs all nine CTest suites. The second selects the isolation suite, which exercises image confinement, guest paths and resource limits.

```sh
(cd build && ctest --output-on-failure)
(cd build && ctest -R '^isolation$' --output-on-failure)
```

For an AddressSanitizer and UndefinedBehaviorSanitizer build with GCC or Clang, use a separate build directory.

```sh
cmake -S . -B build-asan -DMINIOS_SANITIZERS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan --parallel 2
(cd build-asan && ctest --output-on-failure)
```

The benchmark runner writes CSV to standard output and uses `.minios-benchmarks/disk.img`. Save a local run in the build directory and preview the first few rows.

```sh
./build/minios_bench > build/benchmarks.csv
head -n 4 build/benchmarks.csv
```

The CSV compares six schedulers, three page replacement policies and two counter workloads. Times ending in `_ticks` measure simulated execution. `host_ms` measures elapsed host time. [Benchmark workload definitions](../benchmarks/README.md) · [Reference results](../benchmarks/results.csv)
