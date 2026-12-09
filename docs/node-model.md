# Aegis Node & Resource Model

## 1. Purpose

A node represents a compute entity capable of executing jobs. Compute nodes own resources (CPUs, memory, and GPUs), belong to a partition, expose hardware feature tags, and maintain an operational state.

---

## 2. Resource Model (`Resource`)

The `Resource` component tracks compute capacity and allocations:

```text
Resource
 ├── total_cpus / available_cpus
 ├── total_memory / available_memory (MB)
 └── total_gpus / available_gpus
```

### Invariants & Validation

1. **Over-allocation Prevention**: `allocate(cpus, memory, gpus)` verifies `available >= requested` across every resource dimension before committing resources.
2. **Release Validation**: `release(cpus, memory, gpus)` prevents reclaiming more resources than total capacity (`available + released <= total`).

---

## 3. Node Model (`Node`)

A node owns a `Resource` instance, maintains an operational state, and advertises placement attributes:

```text
Node
 ├── ID / Name
 ├── Partition (e.g., default, cpu, gpu)
 ├── Features (e.g., avx512, a100, nvlink)
 ├── State (READY, DRAINING, DOWN)
 └── Resource (CPU + Memory + GPU capacity)
```

### Node States

* `READY`: Healthy and actively accepting workload allocations.
* `DRAINING`: Completing running workloads; rejecting new allocations (maintenance mode).
* `DOWN`: Offline or faulty; cannot host allocations.

### Separation of Responsibilities

* **Node Role**: The node verifies fit (`can_fit(job)` checks `READY` state, partition, required features, and resource capacity) and performs allocation/release accounting on its owned `Resource`.
* **Scheduler Role**: The node does **not** decide which job gets scheduled. All arbitration and ranking decisions remain exclusively in the `Scheduler`.
