# Aegis Execution

## 1. Purpose

Scheduling decides **when and where** work should run.

Execution is responsible for actually launching the operating system process non-blockingly, recording launch accounting metadata, and handing off the active process to the monitoring layer.

---

## 2. Conceptual Flow

```text
                  Scheduler
                      │
                 Allocation (Job, Node)
                      │
                      ▼
                   Executor
                      │
                  fork() & execvp()
                      │
         ┌────────────┴────────────┐
         │ (Child)                 │ (Parent)
         ▼                         ▼
     OS Process           Record Launch Metadata
    (executes task)       (PID, Start Time, Node ID)
         │                         │
         │                         ▼
         │                    JobMonitor
         │                 (waitpid WNOHANG)
         │                         │
         └────────► Exit ◄─────────┘
                      │
             ┌────────┴────────┐
             ▼                 ▼
          Exit 0           Exit != 0 / Signal
             │                 │
             ▼                 ▼
      Job: COMPLETED      Job: FAILED
             │                 │
             └────────┬────────┘
                      │
            Reclaim Node Resources
```

---

## 3. Execution Engine (`Executor`)

The `Executor` handles process launching using standard POSIX system calls:

1. **Argument Vector Assembly**: Builds standard `char* const argv[]` from the job's executable and argument list.
2. **Asynchronous Spawning**: Calls `fork()`. The child process executes `execvp()`, calling `_exit(127)` on execution failure.
3. **Launch Accounting**: The parent process immediately registers runtime metadata:
   - Sets process ID (`pid`).
   - Sets assigned node identifier (`assigned_node_id`).
   - Captures high-resolution start timestamp.
   - Transitions job lifecycle state to `RUNNING`.
4. **Non-blocking Return**: Returns a `LaunchResult` immediately to allow concurrent multi-job execution without stalling the scheduler.
