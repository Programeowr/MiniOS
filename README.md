# MiniOS

MiniOS is a single-core, NachOS-inspired operating system simulator written in C++17 for Linux and WSL2. Its interpreter runs guest assembly against a simulated kernel with process and thread scheduling, synchronization, demand paging, a persistent filesystem and interprocess communication.

For copy-and-paste WSL commands, sample sessions and expected output, start with the **[MiniOS usage guide](docs/usage.md)**.

## Quick start

From the repository root in a Linux or WSL2 terminal, use a regular user account with a C++17 compiler, CMake 3.16 or later, CTest and a build tool such as GNU Make.

```sh
cmake -S . -B build
cmake --build build --parallel 2
(cd build && ctest --output-on-failure)
./build/minios
```

At the `MiniOS>` prompt, queue the bundled greeting, advance the simulation and exit.

```text
run hello
go
shutdown
```

The guest prints `Hello from MiniOS!`. Virtual files persist in `.minios/disk.img` inside the project. Use `./build/minios --storage .minios-lab` to open a separate practice image.

## Explore the simulator

| Task | Where to start |
| --- | --- |
| Compare schedulers or inspect a thread deadlock | [Scheduling](docs/usage.md#compare-schedulers) · [Synchronization and deadlocks](docs/usage.md#compare-thread-synchronization-and-inspect-a-deadlock) |
| Launch child processes or communicate between guests | [Process and IPC walkthrough](docs/usage.md#run-child-processes-and-ipc) |
| Observe page faults or work with virtual files | [Paging and the TLB](docs/usage.md#inspect-paging-and-the-tlb) · [Persistent files](docs/usage.md#work-with-persistent-files) |
| Write a guest program or call the simulated kernel | [Assembly walkthrough](docs/usage.md#write-a-guest-program) · [Instruction set](docs/instructions.md) · [System calls](docs/system-calls.md) |
| Understand resource limits, image confinement and known limitations | [Architecture and isolation](docs/architecture.md) |
| Run sanitizers, isolation tests or benchmarks | [Verification commands](docs/usage.md#run-tests-and-benchmarks) · [Benchmark workloads](benchmarks/README.md) · [Measured results](benchmarks/results.csv) |
