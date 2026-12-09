#pragma once

#include "cluster_engine.h"
#include <cstddef>
#include <string>
#include <vector>

/**
 * @brief Manual Command-Line Interface (CLI) for Aegis Scheduler.
 * 
 * Supports both:
 * 1. Interactive REPL shell (`AegisCLI::run`):
 *    - Flag-based `submit` (Slurm/HTCondor style), `add-node`, `inspect`, `stats`
 *    - Manual lifecycle controls: `step`, `poll`, `run`, `hold`, `release`, `cancel`
 *    - Node & policy controls: `drain`, `ready`, `down`, `policy`, `topo`, `tui`
 * 2. One-shot shell subcommands (`AegisCLI::exec_command`):
 *    - `exec [--cpus N] [--mem MB] [--gpus N] [--limit MS] [--retries N] [--] <cmd> [args...]`
 */
class AegisCLI {
public:
    static void run(ClusterEngine& engine, std::size_t hpx_worker_threads = 1);
    static int run_oneshot_exec(ClusterEngine& engine, const std::vector<std::string>& tokens);
};
