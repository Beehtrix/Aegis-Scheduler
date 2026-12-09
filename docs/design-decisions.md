# Aegis Design Decisions

This document records why important architectural decisions are made.

It should be updated as the project evolves.

---

## Decision 001 — C++

**Decision**

Aegis will be implemented in C++.

**Reason**

Aegis is intended to become an HPC-oriented systems project where direct control over concurrency, resource management and systems-level execution is important.

---

## Decision 002 — Start with basic scheduling

**Decision**

The first implementation focuses on basic scheduling rather than the complete long-term vision.

**Reason**

The agentic and self-healing layers depend on a functioning scheduling and execution foundation.

---

## Decision 003 — Single node before multi-node

**Decision**

Aegis starts with single-node CPU scheduling.

**Reason**

This establishes the fundamental scheduling/resource-allocation model before distributed-system complexity is introduced.

---

## Decision 004 — Do not implement every production feature

**Decision**

Aegis will not reproduce the full feature set of Slurm, HTCondor or another mature scheduler.

**Reason**

Existing systems already solve those problems. Aegis should learn from their architecture and introduce functionality when it serves an actual project requirement.

---

## Decision 005 — Small components

**Decision**

Aegis should be decomposed around meaningful responsibilities.

**Reason**

Small, focused components are easier to understand, test and evolve.

---

## Decision 006 — Documentation before abstraction

**Decision**

Aegis concepts should be documented before unnecessary implementation abstractions are introduced.

**Reason**

The project is intended to develop the author's understanding of HPC scheduler architecture rather than simply reproduce an existing system.

---

## Decision 007 — Future intelligence is separate from V0

**Decision**

Agentic workload understanding, script generation, failure diagnosis and self-healing are long-term capabilities.

**Reason**

They depend on reliable scheduling, execution and monitoring foundations.

---

## Decision 008 — Industry concepts first

**Decision**

Established HPC concepts should be researched before introducing new terminology or abstractions.

**Reason**

Aegis should remain understandable to someone familiar with HPC systems.

---

## Decision 009 — Node and Resource separation

**Decision**

Nodes own Resource instances rather than hardcoding flat allocation variables inside Node or Scheduler.

**Reason**

Allows compute nodes to manage multiple consumable dimensions (CPUs, Memory, future GPUs) cleanly and independently validate capacity without coupling to scheduling policy.

---

## Decision 010 — POSIX process execution and launch accounting

**Decision**

Workloads are launched as operating system child processes using fork and execvp, capturing the process ID, start timestamp, and assigned node in the Job record.

**Reason**

Enables true operating-system process execution and accounting without coupling execution to simulation or in-process mocks.

---

## Decision 011 — Asynchronous workload monitoring and non-blocking reaping

**Decision**

Job execution is decoupled from monitoring. The executor launches processes non-blockingly, and a dedicated JobMonitor polls running processes using waitpid with WNOHANG, harvesting exit codes and automatically reclaiming node resources upon completion.

**Reason**

A synchronous wait loop stalls the scheduler and prevents multiple jobs from executing concurrently across cluster nodes. Non-blocking monitoring enables true parallel workload scheduling and timely resource reclamation.

---

## Decision 012 — Failure classification and HELD quarantine state

**Decision**

Process failures are classified into structured categories (application error, crash signal, execution error, timeout, system error). Environmental and timeout errors place the job into the HELD state with diagnostic reason metadata rather than terminating the job as FAILED.

**Reason**

Following HTCondor's lifecycle model, placing jobs with infrastructure or environment faults on hold preserves the job description and telemetry for diagnostic inspection and automated or manual recovery without requiring resubmission.

---

## Decision 013 — Automated diagnosis and recovery with retry budgets

**Decision**

`RecoveryManager` evaluates quarantined `HELD` jobs against per-job `max_retries` budgets. `TIMEOUT` failures trigger an automatic wall-clock time-limit bump and re-queue (`HELD -> IDLE`), `SYSTEM_ERROR` triggers a transient retry, and `EXECUTION_ERROR` remains `KEPT_HELD` for operator intervention.

**Reason**

Prevents blind retry loops on broken binaries while allowing transient infrastructure faults and underestimated wall-clock limits to self-heal automatically.

---

## Decision 014 — HPX as the asynchronous C++20 runtime

**Decision**

Aegis uses HPX (`HPX::hpx` and `HPX::wrap_main`) under C++20 as its asynchronous tasking runtime, dispatching concurrent launches, monitoring polls, and recovery passes via `hpx::async` / `hpx::when_all` and cooperative `hpx::this_thread::sleep_for`.

**Reason**

Provides a standards-conforming Asynchronous Many-Task runtime foundation for concurrent scheduling and future distributed multi-node execution.

---

## Decision 015 — Requirements/Rank matchmaking, GPU resources, and CTest suite

**Decision**

Extended `Resource` and `Node` to support GPUs, partitions, and hardware feature tags, upgraded `Scheduler` with `FIRST_FIT`, `BEST_FIT`, and `LEAST_LOADED` ranking policies, and extracted `aegis_core` as a static library tested by an automated CTest suite under `tests/`.

**Reason**

Separating eligibility constraints (`Requirements`) from node selection scoring (`Rank`) mirrors HTCondor ClassAd matchmaking and Slurm TRES selection, while CTest unit and integration tests lock in core invariants before distributed execution is introduced.

---

## Decision 016 — Online WorkloadProfiler, Priority Aging, and EASY Backfilling

**Decision**

Added `WorkloadProfiler` to track per-executable runtime EMA and peak bounds for proactive time-limit sizing, alongside `JobQueue::age_jobs()` and bounded EASY backfilling in `Scheduler::schedule_cycle()`.

**Reason**

Mitigates walltime underprediction before dispatch (avoiding wasted timeout cycles), prevents starvation of low-priority jobs, and improves cluster utilization when large head-of-line jobs are blocked.

---

## Decision 017 — hwloc Hardware Discovery, Unified ClusterEngine, CLI, and ncurses TUI

**Decision**

Added `HwlocTopology` using `libhwloc` to discover real host sockets, NUMA domains, cores, PUs, caches, and memory, unified the control plane in `ClusterEngine`, and built both an interactive CLI (`AegisCLI`) and an `ncursesw` TUI dashboard (`AegisTUI`).

**Reason**

Grounding local node capacity in real `hwloc` hardware discovery eliminates hardcoded host specs, while an `ncurses` TUI works seamlessly over both local terminals and SSH HPC sessions alongside a scriptable CLI.

---

## Decision 018 — StateStore Persistence and Dynamic Backfill Slack

**Decision**

Added `StateStore` (`src/Persistence/`) to persist and restore `WorkloadProfiler` EMA telemetry and queued/held `Job` records, and added `JobMonitor::estimate_min_remaining_ms()` to compute dynamic EASY backfill slack from active running jobs.

**Reason**

Ensures learned workload profiles and pending/quarantined jobs survive scheduler restarts, and replaces static backfill slack guesses with live remaining-time bounds.

---

## Decision 019 — Per-Dispatch Epoch Fencing and Fault-Injection Harness

**Decision**

Added a monotonically increasing `dispatch_epoch_` counter on `Job` propagated through `Allocation`, `TrackedJob`, and `MonitoringEvent`. `JobMonitor::poll()` enforces an epoch commit fence (`Job::is_active_epoch()`), rejecting stale/abandoned dispatches with `MonitoringEventType::FENCED` without mutating job state or double-releasing resources. Added a fault-injection CTest suite (`tests/test_fault_injection.cpp`) covering `SIGKILL`, `SIGSTOP` zombie timeouts, `SIGSTOP`/`SIGCONT` transient pauses, and stale epoch fencing.

**Reason**

Adopted from `RohanOnKeys/LangX` supervision-fencing patterns to guarantee that late or frozen worker completions can never corrupt retried jobs or double-release compute resources.
