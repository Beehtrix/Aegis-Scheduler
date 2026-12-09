#pragma once

#include "cluster_engine.h"
#include <cstddef>

/**
 * @brief Interactive command-line shell for Aegis Scheduler.
 * 
 * Provides Slurm/HTCondor-inspired operator commands (topo, nodes, queue,
 * submit, step, run, hold, release, cancel, drain, policy, logs, tui, quit).
 */
class AegisCLI {
public:
    static void run(ClusterEngine& engine, std::size_t hpx_worker_threads = 1);
};
