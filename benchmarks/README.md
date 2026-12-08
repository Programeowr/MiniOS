# MiniOS benchmarks

Build with CMake, then run the benchmarks from the project directory. Save the output in the build directory to compare it with the reference results.

```sh
./build/minios_bench > build/benchmarks.csv
```

The runner uses `.minios-benchmarks/disk.img`. The three suites share the same disk geometry and run workloads sequentially.

- **Scheduling** runs five single-threaded CPU jobs for 40 total busy ticks under FCFS, RR, SJF, SRTF, Priority, and MLFQ. The arrivals are 0, 0, 2, 5, and 8 ticks and the instruction counts are 18, 6, 3, 9, and 4. Independent estimates are 16, 7, 3, 11, and 5 ticks. The input priorities are 1, 2, 0, 3, and 1, with a quantum of 3 and an aging interval of 12.
- **Paging** applies the same 18 references to five pages with three physical frames under FIFO, LRU, and Clock. Every third reference, starting with the first, writes a known byte. The runner verifies the subsequent reads. RAM utilization is sampled at the end of the reference sequence.
- **Synchronization** runs the same two-worker counter with and without a mutex under RR with a one-tick quantum. Each worker reads the counter, yields, increments its local copy, and stores it. The final counter and scheduling metrics reflect that execution.

CPU and RAM utilization are fractions. Throughput is completed processes per simulated tick. `host_ms` is elapsed time measured on the host during the workload, excluding setup, teardown, and CSV output. Host times can vary across runs. Empty cells indicate a metric outside that workload's scope.

[Measured CSV](results.csv)
