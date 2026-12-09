# Aegis Scheduling

## 1. Purpose

The scheduler answers:

> Given waiting jobs and available resources, which job should run, and where?

---

## 2. Job Queue (`JobQueue`)

The `JobQueue` holds submitted jobs waiting for scheduling evaluation:

* **Priority-Aware Ordering**: Workloads with higher priority integer values are placed ahead of lower-priority jobs.
* **Stable FIFO Preservation**: For jobs of equal priority, submission order is strictly preserved.
* **Priority Aging**: `age_jobs(delta)` increments priority of waiting jobs across scheduling cycles to prevent starvation.
* **Direct Inspection & Removal**: Supports queue iteration, peek, pop, and removal by job ID.

---

## 3. Matchmaking: Requirements & Rank (`Scheduler`)

Modeled after HTCondor ClassAd matchmaking (`Requirements` and `Rank`) and Slurm resource selection:

### Requirements (Eligibility Filtering)
A node is eligible for a job only if `node->can_fit(*job)` holds:
1. Node is in `NodeState::READY`.
2. Partition matches if the job specifies `required_partition`.
3. Node possesses all tags in `required_features`.
4. Node `Resource` has sufficient available CPUs, memory, and GPUs.

### Rank (Node Selection Policies)
Among eligible nodes, `Scheduler` selects a target using the configured `SchedulingPolicy`:
* `FIRST_FIT`: Selects the first eligible node in registration order.
* `BEST_FIT`: Bin-packing — selects the eligible node with the fewest remaining free resources after placement, preserving large contiguous nodes for heavy workloads.
* `LEAST_LOADED`: Spread — selects the eligible node with the most remaining free resources to balance cluster load.

### EASY-Style Backfilling
When `head_of_line_slack_ms >= 0` and the highest-priority `IDLE` job cannot fit on any node, the scheduler does not stall the entire queue. Subsequent jobs with a bounded `time_limit_ms` (`0 < time_limit_ms <= head_of_line_slack_ms`) can be backfilled onto available fragments without delaying the head-of-line job.
