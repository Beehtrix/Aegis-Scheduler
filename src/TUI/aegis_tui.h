#pragma once

#include "cluster_engine.h"
#include <cstddef>

/**
 * @brief Interactive ncurses Terminal UI (TUI) for Aegis Scheduler.
 * 
 * Displays real-time hwloc hardware topology, per-node CPU/Memory/GPU
 * utilization bars, color-coded job lifecycle table, and live monitoring,
 * failure-detection, and recovery event streams.
 */
class AegisTUI {
public:
    static void run(ClusterEngine& engine, std::size_t hpx_worker_threads = 1);
};
