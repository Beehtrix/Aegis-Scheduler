# Aegis Diagnosis, Recovery & HPX Runtime

## 1. Purpose

The diagnosis and recovery layer completes the core self-healing pipeline:

```text
Monitoring -> Failure Detection -> Diagnosis & Recovery -> Re-queue / Quarantine
```

When `FailureDetector` quarantines a workload into `JobState::HELD`, `RecoveryManager` inspects the attached `FailureInfo` and retry budget to decide whether the workload can be automatically remediated and re-queued or must remain held for operator intervention.

---

## 2. Recovery Dispositions (`RecoveryDisposition`)

Modeled after HTCondor `periodic_release` / `max_retries` policies and Slurm `--requeue` behavior:

* `RETRIED_WITH_TIME_BUMP`: For `FailureType::TIMEOUT` within the job's `max_retries` budget. Doubles `time_limit_ms`, resets runtime accounting, transitions `HELD -> IDLE`, and re-submits the job to `JobQueue`.
* `RETRIED`: For transient `FailureType::SYSTEM_ERROR` within the retry budget. Releases and re-queues the job.
* `KEPT_HELD`: For environmental/configuration faults (`FailureType::EXECUTION_ERROR`, such as missing binary or permission denied) or when the retry budget is exhausted. The job remains in `HELD` awaiting operator remediation.
* `UNRECOVERABLE`: For `JobState::FAILED` jobs caused by `APPLICATION_ERROR` or `CRASH_SIGNAL`.

---

## 3. HPX Runtime Integration

Aegis uses **HPX** (High Performance ParalleX) as its C++20 Asynchronous Many-Task (AMT) runtime:

* **CMake**: Configured with `find_package(HPX REQUIRED)` and linked against `HPX::hpx` and `HPX::wrap_main`.
* **Asynchronous Task Execution**:
  * Concurrent job launches across scheduled allocations are dispatched via `hpx::async` and synchronized with `hpx::when_all`.
  * Monitoring polls (`JobMonitor::poll`) and recovery passes (`RecoveryManager::process_held_jobs`) execute as lightweight HPX tasks.
  * The event loop yields cooperatively using `hpx::this_thread::sleep_for` without blocking OS worker threads.
