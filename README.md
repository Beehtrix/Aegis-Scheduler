# Aegis Scheduler

Aegis is a C++20 HPC job scheduling and self-healing orchestration system built on the **HPX (High Performance ParalleX)** asynchronous many-task runtime, inspired by **HTCondor** (Job ClassAds, `HELD` quarantine, Requirements/Rank matchmaking) and **Slurm** (`TRES` consumable resource tracking, priority aging, backfilling).

---

## Implemented Architecture

```text
Job Description & Constraints (CPU, Memory, GPU, Partition, Features)
      |
      v
JobQueue (Priority-ordered + Stable FIFO + Priority Aging)
      |
      v
WorkloadProfiler (Online EMA Runtime Learning & Proactive Sizing)
      |
      v
Scheduler (Requirements Filtering + FIRST_FIT / BEST_FIT / LEAST_LOADED + EASY Backfill)
      |
      v
Node & Resource (Consumable CPU/Memory/GPU Accounting & Operational States)
      |
      v
Executor (HPX hpx::async / hpx::when_all + POSIX fork/execvp)
      |
      v
JobMonitor (Non-blocking waitpid WNOHANG + Timeout Enforcement + Resource Reclamation)
      |
      v
FailureDetector (APPLICATION_ERROR, CRASH_SIGNAL, EXECUTION_ERROR, TIMEOUT, SYSTEM_ERROR)
      |
      v
RecoveryManager (Automated Retry with Wall-Clock Bump / HELD Quarantine)
```

---

## Project Structure

```text
Aegis-Scheduler/
├── CMakeLists.txt
├── main.cpp                    # HPX-driven scheduler, monitor, profiler & recovery loop
├── src/
│   ├── Job/                    # Job model, JobState lifecycle & transition invariants
│   ├── Resource/               # Consumable CPU, Memory, and GPU accounting
│   ├── Node/                   # Compute node identity, state, partitions & feature tags
│   ├── Queue/                  # Priority-ordered JobQueue with aging
│   ├── Scheduler/              # Requirements/Rank matchmaking & EASY backfilling
│   ├── Execution/              # Non-blocking POSIX process launcher
│   ├── Monitoring/             # Non-blocking waitpid(WNOHANG) monitor & telemetry events
│   ├── Failure/                # Exit-code/signal/timeout classification & HELD policy
│   ├── Recovery/               # Automated diagnosis, time-limit bump & retry manager
│   ├── Profiler/               # Online EMA runtime profiler & proactive sizing
│   ├── Topology/               # Real host hardware discovery via libhwloc
│   ├── Cluster/                # Unified thread-safe ClusterEngine control plane
│   ├── CLI/                    # Interactive operator shell (sinfo/squeue/submit/hold/cancel)
│   └── TUI/                    # Live ncurses terminal dashboard with hwloc & resource bars
├── tests/                      # CTest unit and integration test suite
└── docs/                       # Architecture, lifecycle, matchmaking, recovery & research docs
```

---

## Building and Running

### Prerequisites
* CMake >= 3.20
* C++20 compiler (GCC or Clang)
* HPX 2.0.0 (`find_package(HPX REQUIRED)`)
* `hwloc` and `ncursesw` (`pkg-config`)

### Build, Test, and Run

```bash
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure

# Launch interactive manual CLI (default)
./build/Aegis_Scheduler cli

# One-shot manual job execution from shell
./build/Aegis_Scheduler exec --cpus 2 --mem 1024 -- /bin/echo "Hello Aegis"

# Launch live ncurses hwloc dashboard
./build/Aegis_Scheduler tui

# Print discovered hwloc hardware topology or node list
./build/Aegis_Scheduler topo
./build/Aegis_Scheduler nodes

# Run automated HPX end-to-end demonstration
./build/Aegis_Scheduler demo
```

---

## Roadmap

1. **Completed**: Single-node & heterogeneous multi-node model (CPU, Memory, GPU, partitions, features), HPX asynchronous runtime, non-blocking monitoring, failure detection, automated recovery, online workload profiling, EASY backfilling, and CTest suite.
2. **Next**: Distributed multi-locality execution over HPX (`hpx::components` worker agents and AGAS/parcelport dispatch), persistent write-ahead job spooling, and cgroups resource isolation.
