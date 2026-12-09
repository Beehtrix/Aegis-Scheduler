#include <hpx/hpx_main.hpp>
#include <hpx/future.hpp>
#include <hpx/thread.hpp>
#include <hpx/runtime_local/runtime_local.hpp>

#include "cluster_engine.h"
#include "aegis_cli.h"
#include "aegis_tui.h"

#include <iostream>
#include <string>
#include <chrono>

namespace {

int run_automated_demo(ClusterEngine& engine, std::size_t hpx_threads) {
    std::cout << "=========================================================\n";
    std::cout << "  Aegis Scheduler (HPX + hwloc) - Automated Demo         \n";
    std::cout << "=========================================================\n";
    std::cout << "HPX Worker OS Threads: " << hpx_threads << "\n\n";
    std::cout << engine.get_topology().to_string_tree() << "\n";

    // Submit diverse workloads
    engine.submit_job("alice", "/bin/echo", {"GPU training task finished cleanly"},
                      2, 2048, 1, 50, 0, 0, "gpu", {"a100"});
    engine.submit_job("bob", "/bin/false", {}, 1, 1024, 0, 40, 0, 0);
    engine.submit_job("carol", "/usr/bin/non_existent_binary_xyz", {}, 1, 1024, 0, 30, 0, 2);
    engine.submit_job("dave", "/bin/sleep", {"1"}, 1, 1024, 0, 20, 450, 2);

    int iteration = 1;
    while (engine.has_pending_or_active()) {
        std::cout << ">>> Iteration " << iteration++ << " <<<\n";

        auto launched = hpx::async([&engine]() {
            return engine.schedule_and_launch_step(1000);
        }).get();

        for (const auto& alloc : launched) {
            std::cout << "  -> Launched [Job " << alloc.job->get_id() << "] on ["
                      << alloc.node->get_name() << "] (PID " << alloc.job->get_pid()
                      << ", Attempt #" << alloc.job->get_retry_count() << ")\n";
        }

        hpx::this_thread::sleep_for(std::chrono::milliseconds(250));

        auto events = hpx::async([&engine]() {
            return engine.poll_and_recover_step();
        }).get();

        for (const auto& ev : events) {
            std::cout << "  " << ev.to_string_summary() << "\n";
        }
    }

    std::cout << "\n=========================================================\n";
    std::cout << "       Final Job Diagnostics & Recovery Report           \n";
    std::cout << "=========================================================\n";
    for (const auto& job : engine.get_all_jobs()) {
        std::cout << "[Job " << job->get_id() << " - " << job->get_owner() << "] "
                  << to_string(job->get_state()) << " | Retries: "
                  << job->get_retry_count() << "/" << job->get_max_retries()
                  << " | Runtime: " << job->get_elapsed_time_ms() << "ms\n";
    }
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    std::size_t hpx_threads = hpx::get_num_worker_threads();

    ClusterEngine engine(SchedulingPolicy::BEST_FIT);
    engine.init_default_cluster(true);

    std::string mode = (argc > 1) ? argv[1] : "--cli";

    if (mode == "--topo" || mode == "topo") {
        std::cout << engine.get_topology().to_string_tree();
        return 0;
    }
    if (mode == "--nodes" || mode == "nodes") {
        for (const auto& node : engine.get_nodes()) {
            std::cout << node->to_string_summary() << "\n";
        }
        return 0;
    }
    if (mode == "--exec" || mode == "exec") {
        std::vector<std::string> exec_args;
        for (int i = 2; i < argc; ++i) {
            exec_args.emplace_back(argv[i]);
        }
        return AegisCLI::run_oneshot_exec(engine, exec_args);
    }
    if (mode == "--demo" || mode == "demo") {
        return run_automated_demo(engine, hpx_threads);
    }
    if (mode == "--tui" || mode == "tui") {
        AegisTUI::run(engine, hpx_threads);
        return 0;
    }
    if (mode == "--cli" || mode == "cli") {
        AegisCLI::run(engine, hpx_threads);
        return 0;
    }

    std::cout << "Usage: Aegis_Scheduler [cli | tui | demo | topo | nodes | exec [flags] -- <cmd> [args...]]\n";
    return 1;
}
