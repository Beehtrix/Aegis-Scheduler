# Aegis Failure Detection & Diagnosis

## 1. Purpose

The failure detection layer bridges workload monitoring and self-healing orchestration.

When an operating system process terminates abnormally, raw integer exit codes or signals provide insufficient context for scheduling remediation. Failure detection classifies terminal outcomes into actionable diagnostic categories, updates the job record with failure details, and determines whether a workload should enter terminal `FAILED` or quarantine `HELD` status.

---

## 2. Failure Classification Model

Modeled after Slurm job states (`FAILED`, `TIMEOUT`, `NODE_FAIL`) and HTCondor `HoldReason` / `HoldReasonCode` attributes:

```text
Process Termination
         │
    waitpid() / WNOHANG
         │
         ├── status == 0 ──────────────► Clean Completion (COMPLETED)
         │
         ├── status != 0
         │        ├── exit 127 ────────► EXECUTION_ERROR (Binary Not Found) ──► HELD
         │        ├── exit 126 ────────► EXECUTION_ERROR (Permission Denied) ─► HELD
         │        ├── other non-zero ──► APPLICATION_ERROR ───────────────────► FAILED
         │
         ├── WIFSIGNALED ──────────────► CRASH_SIGNAL (SIGSEGV/SIGFPE/SIGABRT)► FAILED
         │
         └── Wall-clock limit exceeded ─► TIMEOUT (SIGKILL) ───────────────────► HELD
```

### Failure Types (`FailureType`)

* `APPLICATION_ERROR`: The application ran to execution completion but returned a non-zero exit status (e.g. exit code 1).
* `CRASH_SIGNAL`: The application aborted abruptly due to an unhandled POSIX signal (such as `SIGSEGV` segmentation fault or `SIGFPE` arithmetic error).
* `EXECUTION_ERROR`: The system launcher failed to load or run the executable (missing file `ENOENT` / 127, permission denied `EACCES` / 126).
* `TIMEOUT`: The workload exceeded its configured wall-clock time limit. The monitor terminates the runaway process with `SIGKILL`.
* `SYSTEM_ERROR`: Operating system or scheduler runtime failure (`fork` failure, `waitpid` error).

---

## 3. The `HELD` State Invariant

A central principle adopted from HTCondor is distinguishing fatal application failure from environment or configuration faults:
* **Application Errors & Crashes**: Marked as `JobState::FAILED`. The workload executed as requested, and the defect lies within the user application logic.
* **Execution & Timeout Errors**: Placed in `JobState::HELD`. The job remains preserved in the queue metadata with its `FailureInfo` attached, allowing automated recovery (e.g. path remapping, resource bumping) or operator intervention via release without requiring the user to recreate the job submission.
