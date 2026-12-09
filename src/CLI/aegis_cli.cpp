#include "aegis_cli.h"
#include "aegis_tui.h"
#include <iostream>
#include <sstream>
#include <thread>
#include <chrono>

namespace {

void print_help() {
    std::cout << "Aegis Scheduler CLI Commands:\n"
              << "  help                                          Show this help\n"
              << "  topo                                          Show hwloc hardware topology\n"
              << "  nodes | sinfo                                 Show compute nodes and resources\n"
              << "  queue | squeue                                Show all jobs and states\n"
              << "  submit <cpu> <mem> <gpu> <pri> <ms> <ret> <cmd> [args...]\n"
              << "                                                Submit a new job\n"
              << "  step [n]                                      Run n scheduler+monitor cycles (default 1)\n"
              << "  run                                           Run event loop until queue & active jobs finish\n"
              << "  hold <job_id>                                 Place IDLE job on HOLD\n"
              << "  release <job_id>                              Release HELD job back to IDLE\n"
              << "  cancel <job_id>                               Cancel job (SIGTERM if RUNNING)\n"
              << "  drain <node_id> | ready <node_id>             Set node state to DRAINING or READY\n"
              << "  policy <first_fit|best_fit|least_loaded>      Switch scheduling Rank policy\n"
              << "  logs                                          Show recent scheduler/recovery events\n"
              << "  tui                                           Launch live ncurses dashboard\n"
              << "  quit | exit                                   Exit Aegis CLI\n";
}

void print_nodes(const ClusterEngine& engine) {
    std::cout << "\nCompute Nodes:\n";
    for (const auto& node : engine.get_nodes()) {
        std::cout << "  " << node->to_string_summary() << "\n";
    }
    std::cout << "\n";
}

void print_jobs(const ClusterEngine& engine) {
    auto jobs = engine.get_all_jobs();
    std::cout << "\nJobs (" << jobs.size() << " total):\n";
    for (const auto& j : jobs) {
        std::cout << "  [Job " << j->get_id() << "] "
                  << "Owner: " << j->get_owner() << " | "
                  << "State: " << to_string(j->get_state()) << " | "
                  << "Pri: " << j->get_priority() << " | "
                  << "Req: " << j->get_requested_cpus() << "C/"
                  << j->get_requested_memory() << "MB/"
                  << j->get_requested_gpus() << "G | "
                  << "Retry: " << j->get_retry_count() << "/" << j->get_max_retries() << " | "
                  << "Exec: " << j->get_executable();
        if (j->get_failure_info().has_failed()) {
            std::cout << " (" << to_string(j->get_failure_info().type) << ")";
        }
        std::cout << "\n";
    }
    std::cout << "\n";
}

} // namespace

void AegisCLI::run(ClusterEngine& engine, std::size_t hpx_worker_threads) {
    std::cout << "=========================================================\n";
    std::cout << "      Aegis Scheduler Interactive CLI (HPX Runtime)      \n";
    std::cout << "=========================================================\n";
    std::cout << "HPX Worker Threads: " << hpx_worker_threads
              << " | Type 'help' for commands or 'tui' for live dashboard.\n\n";

    std::string line;
    while (true) {
        std::cout << "aegis> " << std::flush;
        if (!std::getline(std::cin, line)) {
            break;
        }

        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }

        if (cmd == "quit" || cmd == "exit") {
            break;
        } else if (cmd == "help") {
            print_help();
        } else if (cmd == "topo") {
            std::cout << "\n" << engine.get_topology().to_string_tree() << "\n";
        } else if (cmd == "nodes" || cmd == "sinfo") {
            print_nodes(engine);
        } else if (cmd == "queue" || cmd == "squeue") {
            print_jobs(engine);
        } else if (cmd == "submit") {
            int cpus = 0, mem = 0, gpus = 0, pri = 0, retries = 0;
            int64_t limit_ms = 0;
            std::string exec;
            if (!(iss >> cpus >> mem >> gpus >> pri >> limit_ms >> retries >> exec)) {
                std::cout << "Usage: submit <cpu> <mem_mb> <gpu> <pri> <time_limit_ms> <max_retries> <cmd> [args...]\n";
                continue;
            }
            std::vector<std::string> args;
            std::string arg;
            while (iss >> arg) {
                args.push_back(arg);
            }
            int id = engine.submit_job("cli-user", exec, args, cpus, mem, gpus, pri, limit_ms, retries);
            std::cout << "Submitted Job " << id << "\n";
        } else if (cmd == "step") {
            int n = 1;
            if (iss >> n && n < 1) n = 1;
            for (int i = 0; i < n; ++i) {
                engine.schedule_and_launch_step(1000);
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                auto evs = engine.poll_and_recover_step();
                for (const auto& ev : evs) {
                    std::cout << "  " << ev.to_string_summary() << "\n";
                }
            }
        } else if (cmd == "run") {
            while (engine.has_pending_or_active()) {
                engine.schedule_and_launch_step(1000);
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                auto evs = engine.poll_and_recover_step();
                for (const auto& ev : evs) {
                    std::cout << "  " << ev.to_string_summary() << "\n";
                }
            }
            std::cout << "All pending and active jobs processed.\n";
        } else if (cmd == "hold") {
            int id = -1;
            if (iss >> id && engine.hold_job(id)) {
                std::cout << "Job " << id << " placed on HOLD.\n";
            } else {
                std::cout << "Failed to hold job (must be IDLE).\n";
            }
        } else if (cmd == "release") {
            int id = -1;
            if (iss >> id && engine.release_job(id)) {
                std::cout << "Job " << id << " released to IDLE.\n";
            } else {
                std::cout << "Failed to release job (must be HELD).\n";
            }
        } else if (cmd == "cancel") {
            int id = -1;
            if (iss >> id && engine.cancel_job(id)) {
                std::cout << "Cancel requested for Job " << id << ".\n";
            } else {
                std::cout << "Failed to cancel job.\n";
            }
        } else if (cmd == "drain") {
            int nid = -1;
            if (iss >> nid && engine.set_node_state(nid, NodeState::DRAINING)) {
                std::cout << "Node " << nid << " set to DRAINING.\n";
            } else {
                std::cout << "Node not found.\n";
            }
        } else if (cmd == "ready") {
            int nid = -1;
            if (iss >> nid && engine.set_node_state(nid, NodeState::READY)) {
                std::cout << "Node " << nid << " set to READY.\n";
            } else {
                std::cout << "Node not found.\n";
            }
        } else if (cmd == "policy") {
            std::string p;
            if (iss >> p) {
                if (p == "first_fit") engine.set_policy(SchedulingPolicy::FIRST_FIT);
                else if (p == "best_fit") engine.set_policy(SchedulingPolicy::BEST_FIT);
                else if (p == "least_loaded") engine.set_policy(SchedulingPolicy::LEAST_LOADED);
                else std::cout << "Unknown policy. Use: first_fit | best_fit | least_loaded\n";
            }
        } else if (cmd == "logs") {
            for (const auto& l : engine.get_recent_logs(25)) {
                std::cout << "  " << l << "\n";
            }
        } else if (cmd == "tui") {
            AegisTUI::run(engine, hpx_worker_threads);
        } else {
            std::cout << "Unknown command '" << cmd << "'. Type 'help' for usage.\n";
        }
    }
}
