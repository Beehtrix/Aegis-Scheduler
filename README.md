<p align="center">
  <img src="assets/banner.png" alt="Aegis Scheduler Banner" width="100%" />
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus" alt="C++20" />
  <img src="https://img.shields.io/badge/Runtime-HPX%202.0.0-6366F1?style=flat-square" alt="HPX 2.0.0" />
  <img src="https://img.shields.io/badge/Topology-hwloc-0EA5E9?style=flat-square" alt="hwloc" />
  <img src="https://img.shields.io/badge/TUI-ncursesw-10B981?style=flat-square" alt="ncursesw" />
  <img src="https://img.shields.io/badge/Tests-CTest%209%2F9-22C55E?style=flat-square" alt="CTest 9/9" />
  <a href="https://izpiz06.github.io/Aegis-Scheduler/index.html"><img src="https://img.shields.io/badge/Docs-Doxygen%20Pages-0EA5E9?style=flat-square" alt="Doxygen Docs" /></a>
  <img src="https://img.shields.io/badge/License-MIT-slate?style=flat-square" alt="License" />
</p>

---

**Aegis Scheduler** is a C++20 High-Performance Computing (HPC) job scheduling and self-healing orchestration engine built on the **HPX (High Performance ParalleX)** asynchronous many-task runtime. Its job lifecycle, matchmaking, and resource accounting models are grounded in **HTCondor** (Job ClassAds, `HELD` quarantine, `Requirements`/`Rank`) and **Slurm** (`TRES` consumable resources, priority aging, EASY backfilling).

---

## Architecture Pipeline

```text
Job Description & Constraints (CPU, Memory, GPU, Partition, Features)
      |
      v
JobQueue (Priority-Ordered + Stable FIFO + Priority Aging)
      |
      v
WorkloadProfiler (Online EMA Runtime Learning & Proactive Sizing)
      |
      v
Scheduler (Requirements Filtering + FIRST_FIT / BEST_FIT / LEAST_LOADED + EASY Backfill)
      |
      v
Node & Resource (hwloc Host Discovery + Consumable CPU / Memory / GPU Accounting)
      |
      v
Executor (HPX hpx::async / hpx::when_all + Non-Blocking POSIX fork/execvp)
      |
      v
JobMonitor (Non-Blocking waitpid WNOHANG + Timeout Enforcement + Resource Reclamation)
      |
      v
FailureDetector (APPLICATION_ERROR, CRASH_SIGNAL, EXECUTION_ERROR, TIMEOUT, SYSTEM_ERROR)
      |
      v
RecoveryManager (Automated Retry with Wall-Clock Bump / HELD Quarantine)
```

---

## Core Capabilities

| Subsystem | Implementation Highlights |
| :--- | :--- |
| **HPX Runtime** | Asynchronous task dispatch (`hpx::async`, `hpx::when_all`) and cooperative yielding (`hpx::this_thread::sleep_for`). |
| **Hardware Topology (`hwloc`)** | Live discovery of sockets, NUMA domains, physical cores, logical PUs, L1/L2/L3 caches, and RAM via `libhwloc`. |
| **Matchmaking & Policies** | HTCondor-style `Requirements` (node state, partition, features, CPU/Mem/GPU) and `Rank` (`FIRST_FIT`, `BEST_FIT`, `LEAST_LOADED`). |
| **Backfilling & Aging** | Priority aging (`age_jobs`) to prevent starvation and dynamic EASY-style backfilling using live remaining-time slack (`estimate_min_remaining_ms`). |
| **Fault Tolerance & Fencing** | Per-dispatch monotonic epoch fencing (`MonitoringEventType::FENCED`) prevents stale/abandoned workers from corrupting state or double-releasing resources. |
| **Failure Detection & Recovery** | Classifies exit codes, POSIX signals, and timeouts; routes environmental/timeout faults to `HELD` quarantine with automatic time-limit bumps. |
| **Online Workload Profiling** | Per-executable Exponential Moving Average (EMA) and peak runtime tracking to proactively adjust underestimated time limits before dispatch. |
| **State Persistence** | `StateStore` persists and restores `WorkloadProfiler` telemetry and queued/held `Job` records across restarts. |
| **Operator Interfaces** | One-shot manual CLI (`exec`, `topo`, `nodes`), interactive REPL (`cli` with `save`/`load`/`inspect`/`stats`), and live `ncursesw` dashboard (`tui`). |

---

## Project Structure

```text
Aegis-Scheduler/
├── CMakeLists.txt
├── assets/
│   └── banner.png
├── main.cpp                    # Entry point (cli, tui, exec, topo, nodes, demo)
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
│   ├── Persistence/            # StateStore for Job & WorkloadProfiler persistence
│   ├── Cluster/                # Unified thread-safe ClusterEngine control plane
│   ├── CLI/                    # Manual & interactive operator shell
│   └── TUI/                    # Live ncursesw terminal dashboard
├── tests/                      # CTest unit, persistence & fault-injection suite (9 targets)
└── docs/                       # Architecture, lifecycle, matchmaking, recovery & research docs
```

---

## Building and Running

### Prerequisites

* CMake >= 3.20
* C++20 compiler (GCC or Clang)
* `pkg-config`, `hwloc`, and `ncursesw`
* Optional: HPX 2.0.0 (`find_package(HPX)`) for the full `Aegis_Scheduler` runtime binary

Install system dependencies:

```bash
# Ubuntu / Debian
sudo apt update && sudo apt install -y cmake g++ pkg-config libhwloc-dev libncurses-dev

# macOS (Homebrew)
brew install cmake pkg-config hwloc ncurses

# vcpkg
vcpkg install hwloc ncurses
```

### Build, Test & Docs

```bash
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure

# Enforce line-length (NOC <= 120) and file-length (LOC <= 500) limits
python3 scripts/check_limits.py --max-chars 120 --max-lines 500

# Generate Doxygen HTML documentation (requires doxygen + graphviz)
doxygen Doxyfile
```

### Usage Modes

```bash
# Launch interactive manual CLI (default)
./build/Aegis_Scheduler cli

# One-shot manual job execution from shell
./build/Aegis_Scheduler exec --cpus 2 --mem 1024 -- /bin/echo "Hello Aegis"

# Launch live ncurses hwloc dashboard
./build/Aegis_Scheduler tui

# Print discovered hwloc hardware topology or registered nodes
./build/Aegis_Scheduler topo
./build/Aegis_Scheduler nodes

# Run automated HPX end-to-end demonstration
./build/Aegis_Scheduler demo
```

---

## Documentation

* **[Live API & Architecture Docs (Doxygen)](https://izpiz06.github.io/Aegis-Scheduler/index.html)**
* [Architecture Overview](docs/architecture.md)
* [Job Model](docs/job-model.md) and [Job Lifecycle](docs/job-lifecycle.md)
* [Node & Resource Model](docs/node-model.md)
* [Scheduling, Matchmaking & Backfilling](docs/scheduling.md)
* [Execution](docs/execution.md) and [Workload Monitoring](docs/monitoring.md)
* [Failure Detection](docs/failure-detection.md) and [Diagnosis & Recovery](docs/recovery.md)
* [Novel Research & Adaptive Scheduling](docs/research-and-adaptive-scheduling.md)
* [Design Decisions Log](docs/design-decisions.md)

---

## Roadmap

1. **Completed**: Single-node & heterogeneous multi-node resource model (CPU, Memory, GPU, partitions, features), HPX asynchronous runtime, `hwloc` discovery, non-blocking monitoring, per-dispatch epoch fencing, failure detection, automated recovery, online workload profiling, dynamic EASY backfilling, `StateStore` persistence, manual CLI, `ncursesw` TUI, and 9 CTest suites (including `SIGKILL`/`SIGSTOP`/fence fault injection).
2. **Next**: Distributed multi-locality execution over HPX (`hpx::components` worker agents with `supervision_dispatch` heartbeats and AGAS/parcelport dispatch) and Linux `cgroups v2` resource isolation.

---

## References & Related Repositories

### Production HPC Schedulers (Conceptual Models)
* **HTCondor** ([htcondor/htcondor](https://github.com/htcondor/htcondor) | [Docs](https://htcondor.readthedocs.io/)) — Job ClassAd model, `JobStatus` lifecycle (`IDLE`, `RUNNING`, `HELD`, `COMPLETED`, `REMOVED`), `Requirements`/`Rank` matchmaking, `HoldReason` quarantine, and retry policies.
* **Slurm** ([SchedMD/slurm](https://github.com/SchedMD/slurm) | [Docs](https://slurm.schedmd.com/)) — Consumable resource accounting (`TRES`), node operational states (`READY`, `DRAINING`, `DOWN`), priority aging, and EASY backfilling.

### Runtime & System Libraries
* **HPX** ([STEllAR-GROUP/hpx](https://github.com/STEllAR-GROUP/hpx) | [Docs](https://hpx-docs.stellar-group.org/)) — C++20 Asynchronous Many-Task (AMT) runtime powering concurrent task dispatch (`hpx::async`, `hpx::when_all`) and cooperative scheduling.
* **hwloc** ([open-mpi/hwloc](https://github.com/open-mpi/hwloc)) — Hardware locality discovery for sockets, NUMA domains, physical cores, logical PUs, cache hierarchy, and RAM.
* **ncursesw** — Terminal UI library powering the live `tui` dashboard.

### Fault Tolerance & Supervision Inspiration
* **LangX** ([RohanOnKeys/LangX](https://github.com/RohanOnKeys/LangX)) — Inspiration for per-dispatch monotonic epoch fencing, coordinator commit-fence semantics, HPX `supervision_dispatch` patterns, and the `F0`–`F9` fault-injection test matrix (`SIGKILL`, `SIGSTOP`/`SIGCONT`, stale epoch rejection).

---

## Contact

For questions, research collaborations, or security/conduct reports, contact the maintainer (`@Izpiz06`):
* `mdizaan1192@gmail.com`
* `izpizdev@gmail.com`
