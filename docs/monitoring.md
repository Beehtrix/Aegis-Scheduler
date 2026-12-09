# Aegis Workload Monitoring

## 1. Purpose

Workload monitoring observes executing jobs and active compute nodes over time.

While scheduling decides when and where work should be placed, and execution spawns the operating system process, monitoring is responsible for:
- Tracking live process execution non-blockingly.
- Capturing process exit codes, signals, and elapsed wall-clock runtime.
- Accurately updating the job lifecycle state upon completion or failure.
- Ensuring compute node resources are immediately reclaimed when jobs terminate.
- Emitting telemetry events for auditing and subsequent failure detection.

---

## 2. Conceptual Architecture

In production HPC schedulers (such as Slurm's `slurmd`/`slurmstepd` and HTCondor's `condor_shadow`/`condor_starter`), monitoring operates asynchronously so that running workloads do not stall the main scheduling event loop:

```text
               Scheduler Cycle
                     │
               Launch Job (Async)
                     │
          ┌──────────┴──────────┐
          │                     │
          ▼                     ▼
     Child Process        JobMonitor
    (fork + execvp)     (waitpid WNOHANG)
          │                     │
          │                     │ (periodic poll)
          ▼                     ▼
    Process Exits ────► Detect Termination
                                │
                        Harvest Exit Code
                                │
                       Update Job State
                                │
                      Reclaim Node Capacity
                                │
                       Emit MonitoringEvent
```

---

## 3. Monitoring Components

### MonitoringEvent

Structured telemetry record capturing:
- `job_id`: Unique identifier of the finished job.
- `node_id` and `node_name`: The host node where execution took place.
- `epoch`: The `dispatch_epoch` associated with the tracked launch.
- `type`: Category (`STARTED`, `COMPLETED`, `FAILED`, `HELD`, `TIMEOUT`, `FENCED`).
- `exit_code`: Numeric exit status from the operating system.
- `elapsed_ms`: Wall-clock execution duration in milliseconds.
- `message`: Diagnostic description.

### JobMonitor

The tracking engine maintaining active allocations:
- `track(allocation)`: Registers a running job, its assigned node, and its active `dispatch_epoch`.
- `poll()`: Performs a non-blocking check (`waitpid` with `WNOHANG`) across all actively tracked jobs, enforcing the commit fence (`job->is_active_epoch(tracked.epoch)`). Stale epochs emit `MonitoringEventType::FENCED` without mutating state or double-releasing node resources.
- `estimate_min_remaining_ms()`: Computes live remaining wall-clock time across active time-bounded jobs for dynamic EASY backfilling.
- Automatic Cleanup: Removes terminated jobs by `(job_id, epoch)` and returns allocated CPU, memory, and GPU capacity back to the assigned node.

---

## 4. Separation of Responsibilities

- **Executor**: Spawns OS processes non-blockingly and records launch timestamps and PIDs. It does not block waiting for work to complete.
- **JobMonitor**: Observes running processes over time, reaps terminated processes, and releases node resources.
- **Scheduler**: Focuses purely on evaluating queue priorities and node availability during each scheduling cycle, without managing process-level polling directly.
