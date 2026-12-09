#include "aegis_cli.h"
#include "aegis_tui.h"
#include <iostream>
#include <sstream>
#include <thread>
#include <chrono>
#include <algorithm>

namespace {

struct SubmitSpec {
    std::string owner = "cli-user";
    int cpus = 1;
    int memory_mb = 512;
    int gpus = 0;
    int priority = 10;
    int64_t time_limit_ms = 0;
    int max_retries = 0;
    std::string partition;
    std::vector<std::string> features;
    std::string executable;
    std::vector<std::string> arguments;
    bool valid = false;
    std::string error;
};

SubmitSpec parse_submit_tokens(const std::vector<std::string>& tokens, size_t start_idx) {
    SubmitSpec spec;
    size_t i = start_idx;

    while (i < tokens.size()) {
        const std::string& tok = tokens[i];
        if (tok == "--") {
            ++i;
            break;
        }
        if (tok.rfind("--", 0) != 0) {
            break; // First non-flag token is the executable
        }

        auto need_val = [&](const std::string& flag) -> const std::string* {
            if (i + 1 >= tokens.size()) {
                spec.error = "Missing value for " + flag;
                return nullptr;
            }
            return &tokens[++i];
        };

        try {
            if (tok == "--cpus" || tok == "--cpu") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.cpus = std::stoi(*v);
            } else if (tok == "--mem" || tok == "--memory") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.memory_mb = std::stoi(*v);
            } else if (tok == "--gpus" || tok == "--gpu") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.gpus = std::stoi(*v);
            } else if (tok == "--pri" || tok == "--priority") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.priority = std::stoi(*v);
            } else if (tok == "--limit" || tok == "--time-limit") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.time_limit_ms = std::stoll(*v);
            } else if (tok == "--retries") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.max_retries = std::stoi(*v);
            } else if (tok == "--part" || tok == "--partition") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.partition = *v;
            } else if (tok == "--feat" || tok == "--feature") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.features.push_back(*v);
            } else if (tok == "--owner") {
                const auto* v = need_val(tok);
                if (!v) return spec;
                spec.owner = *v;
            } else {
                spec.error = "Unknown flag: " + tok;
                return spec;
            }
        } catch (const std::exception&) {
            spec.error = "Invalid numeric value for " + tok;
            return spec;
        }
        ++i;
    }

    if (i >= tokens.size()) {
        spec.error = "Missing executable command";
        return spec;
    }

    spec.executable = tokens[i++];
    while (i < tokens.size()) {
        spec.arguments.push_back(tokens[i++]);
    }
    spec.valid = true;
    return spec;
}

std::vector<std::string> tokenize_line(const std::string& line) {
    std::vector<std::string> tokens;
    std::string cur;
    bool in_quotes = false;
    char quote_char = '"';

    for (char c : line) {
        if (in_quotes) {
            if (c == quote_char) {
                in_quotes = false;
            } else {
                cur.push_back(c);
            }
        } else if (c == '"' || c == '\'') {
            in_quotes = true;
            quote_char = c;
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            if (!cur.empty()) {
                tokens.push_back(cur);
                cur.clear();
            }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) {
        tokens.push_back(cur);
    }
    return tokens;
}

void print_help() {
    std::cout << "Aegis Scheduler Manual CLI Commands:\n"
              << "  help                                          Show this help\n"
              << "  topo                                          Show hwloc hardware topology\n"
              << "  nodes | sinfo                                 Show compute nodes and resources\n"
              << "  add-node <name> [--cpus N] [--mem MB] [--gpus N] [--part P] [--feat F]\n"
              << "                                                Register a compute node manually\n"
              << "  queue | squeue                                Show all jobs and states\n"
              << "  inspect <job_id>                              Show full job ClassAd/diagnostic details\n"
              << "  submit [flags...] [--] <cmd> [args...]        Submit job (defaults: 1C, 512MB, pri 10)\n"
              << "    Flags: --cpus N  --mem MB  --gpus N  --pri N  --limit MS  --retries N\n"
              << "           --part NAME  --feat TAG  --owner USER\n"
              << "  step [n]                                      Run n schedule+launch+monitor cycles\n"
              << "  poll                                          Poll active jobs & run recovery only\n"
              << "  run                                           Run event loop until queue & active jobs finish\n"
              << "  hold <job_id> | release <job_id>              Quarantine or release job\n"
              << "  cancel <job_id>                               Cancel job (SIGTERM if RUNNING)\n"
              << "  drain <nid> | ready <nid> | down <nid>        Change node operational state\n"
              << "  policy <first_fit|best_fit|least_loaded>      Switch scheduling Rank policy\n"
              << "  stats                                         Show WorkloadProfiler EMA telemetry\n"
              << "  save [prefix] | load [prefix]                 Persist/restore jobs & profiler state\n"
              << "  logs                                          Show recent scheduler/recovery events\n"
              << "  tui                                           Launch live ncurses dashboard\n"
              << "  quit | exit                                   Exit Aegis CLI\n";
}

void print_nodes(const ClusterEngine& engine) {
    std::cout << "\nCompute Nodes:\n";
    for (const auto& node : engine.get_nodes()) {
        std::cout << "  " << node->to_string_summary();
        const auto& feats = node->get_features();
        if (!feats.empty()) {
            std::cout << " | Features: ";
            bool first = true;
            for (const auto& f : feats) {
                if (!first) std::cout << ",";
                std::cout << f;
                first = false;
            }
        }
        std::cout << "\n";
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
                  << "Limit: " << j->get_time_limit_ms() << "ms | "
                  << "Retry: " << j->get_retry_count() << "/" << j->get_max_retries() << " | "
                  << "Exec: " << j->get_executable();
        if (j->get_failure_info().has_failed()) {
            std::cout << " (" << to_string(j->get_failure_info().type) << ")";
        }
        std::cout << "\n";
    }
    std::cout << "\n";
}

void print_job_inspect(const ClusterEngine& engine, int job_id) {
    for (const auto& j : engine.get_all_jobs()) {
        if (j->get_id() == job_id) {
            std::cout << "\n[Job " << j->get_id() << " Inspection]\n"
                      << "  Owner          : " << j->get_owner() << "\n"
                      << "  State          : " << to_string(j->get_state()) << "\n"
                      << "  Executable     : " << j->get_executable() << "\n"
                      << "  Priority       : " << j->get_priority() << "\n"
                      << "  Requested      : " << j->get_requested_cpus() << " CPUs, "
                      << j->get_requested_memory() << " MB, "
                      << j->get_requested_gpus() << " GPUs\n"
                      << "  Partition Req  : "
                      << (j->get_required_partition().empty() ? "(any)" : j->get_required_partition())
                      << "\n"
                      << "  Time Limit     : " << j->get_time_limit_ms() << " ms\n"
                      << "  Assigned Node  : " << j->get_assigned_node_id() << "\n"
                      << "  PID            : " << j->get_pid() << "\n"
                      << "  Exit Code      : " << j->get_exit_code() << "\n"
                      << "  Elapsed        : " << j->get_elapsed_time_ms() << " ms\n"
                      << "  Retries        : " << j->get_retry_count() << "/" << j->get_max_retries() << "\n";
            const auto& fi = j->get_failure_info();
            if (fi.has_failed()) {
                std::cout << "  Failure Type   : " << to_string(fi.type) << "\n"
                          << "  Failure Reason : " << fi.reason << "\n";
            }
            std::cout << "\n";
            return;
        }
    }
    std::cout << "Job " << job_id << " not found.\n";
}

void print_stats(const ClusterEngine& engine) {
    auto snap = engine.get_profiler_snapshot();
    std::cout << "\nWorkloadProfiler Telemetry (" << snap.size() << " executable(s)):\n";
    for (const auto& [exec, st] : snap) {
        std::cout << "  " << exec
                  << " | Runs: " << st.total_runs
                  << " | OK: " << st.completions
                  << " | Fail: " << st.failures
                  << " | Timeout: " << st.timeouts
                  << " | EMA: " << static_cast<int64_t>(st.ema_runtime_ms) << "ms"
                  << " | Peak: " << st.max_runtime_ms << "ms"
                  << " | FailRate: " << (st.failure_rate() * 100.0) << "%\n";
    }
    std::cout << "\n";
}

} // namespace

int AegisCLI::run_oneshot_exec(ClusterEngine& engine, const std::vector<std::string>& tokens) {
    SubmitSpec spec = parse_submit_tokens(tokens, 0);
    if (!spec.valid) {
        std::cerr << "Error: " << spec.error << "\n"
                  << "Usage: Aegis_Scheduler exec [--cpus N] [--mem MB] [--gpus N] [--pri N] "
                  << "[--limit MS] [--retries N] [--part P] [--feat F] [--] <cmd> [args...]\n";
        return 1;
    }

    int jid = engine.submit_job(
        spec.owner, spec.executable, spec.arguments,
        spec.cpus, spec.memory_mb, spec.gpus,
        spec.priority, spec.time_limit_ms, spec.max_retries,
        spec.partition, spec.features
    );

    while (engine.has_pending_or_active()) {
        engine.schedule_and_launch_step(1000);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        auto evs = engine.poll_and_recover_step();
        for (const auto& ev : evs) {
            std::cerr << "[aegis] " << ev.to_string_summary() << "\n";
        }
        // Avoid spinning forever if job cannot fit any node
        bool still_idle = false;
        for (const auto& j : engine.get_all_jobs()) {
            if (j->get_id() == jid && j->get_state() == JobState::IDLE) {
                still_idle = true;
            }
        }
        if (still_idle && engine.active_count() == 0) {
            std::cerr << "[aegis] Job " << jid << " cannot fit any READY node; aborting wait.\n";
            return 2;
        }
    }

    for (const auto& j : engine.get_all_jobs()) {
        if (j->get_id() == jid) {
            return (j->get_state() == JobState::COMPLETED) ? 0 : (j->get_exit_code() != 0 ? j->get_exit_code() : 1);
        }
    }
    return 1;
}

void AegisCLI::run(ClusterEngine& engine, std::size_t hpx_worker_threads) {
    std::cout << "=========================================================\n";
    std::cout << "      Aegis Scheduler Manual CLI (HPX + hwloc)           \n";
    std::cout << "=========================================================\n";
    std::cout << "HPX Worker Threads: " << hpx_worker_threads
              << " | Type 'help' for commands or 'tui' for live dashboard.\n\n";

    std::string line;
    while (true) {
        std::cout << "aegis> " << std::flush;
        if (!std::getline(std::cin, line)) {
            break;
        }

        auto tokens = tokenize_line(line);
        if (tokens.empty()) {
            continue;
        }

        const std::string& cmd = tokens[0];

        if (cmd == "quit" || cmd == "exit") {
            break;
        } else if (cmd == "help") {
            print_help();
        } else if (cmd == "topo") {
            std::cout << "\n" << engine.get_topology().to_string_tree() << "\n";
        } else if (cmd == "nodes" || cmd == "sinfo") {
            print_nodes(engine);
        } else if (cmd == "add-node") {
            if (tokens.size() < 2) {
                std::cout << "Usage: add-node <name> [--cpus N] [--mem MB] [--gpus N] [--part P] [--feat F]\n";
                continue;
            }
            std::string name = tokens[1];
            int cpus = 4, mem = 8192, gpus = 0;
            std::string part = "default";
            std::vector<std::string> feats;
            for (size_t i = 2; i + 1 < tokens.size(); ++i) {
                if (tokens[i] == "--cpus") cpus = std::stoi(tokens[++i]);
                else if (tokens[i] == "--mem") mem = std::stoi(tokens[++i]);
                else if (tokens[i] == "--gpus") gpus = std::stoi(tokens[++i]);
                else if (tokens[i] == "--part") part = tokens[++i];
                else if (tokens[i] == "--feat") feats.push_back(tokens[++i]);
            }
            int next_nid = static_cast<int>(engine.get_nodes().size()) + 1;
            auto n = std::make_shared<Node>(next_nid, name, cpus, mem, gpus, part, feats);
            engine.add_node(n);
            std::cout << "Added Node " << next_nid << " (" << name << ")\n";
        } else if (cmd == "queue" || cmd == "squeue") {
            print_jobs(engine);
        } else if (cmd == "inspect" && tokens.size() >= 2) {
            print_job_inspect(engine, std::stoi(tokens[1]));
        } else if (cmd == "submit") {
            SubmitSpec spec = parse_submit_tokens(tokens, 1);
            if (!spec.valid) {
                std::cout << "Error: " << spec.error << "\n"
                          << "Usage: submit [--cpus N] [--mem MB] [--gpus N] [--pri N] "
                          << "[--limit MS] [--retries N] [--part P] [--feat F] [--] <cmd> [args...]\n";
                continue;
            }
            int id = engine.submit_job(
                spec.owner, spec.executable, spec.arguments,
                spec.cpus, spec.memory_mb, spec.gpus,
                spec.priority, spec.time_limit_ms, spec.max_retries,
                spec.partition, spec.features
            );
            std::cout << "Submitted Job " << id << "\n";
        } else if (cmd == "step") {
            int n = (tokens.size() >= 2) ? std::max(1, std::stoi(tokens[1])) : 1;
            for (int i = 0; i < n; ++i) {
                auto launched = engine.schedule_and_launch_step(1000);
                for (const auto& a : launched) {
                    std::cout << "  -> Launched Job " << a.job->get_id() << " on " << a.node->get_name() << "\n";
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                auto evs = engine.poll_and_recover_step();
                for (const auto& ev : evs) {
                    std::cout << "  " << ev.to_string_summary() << "\n";
                }
            }
        } else if (cmd == "poll") {
            auto evs = engine.poll_and_recover_step();
            if (evs.empty()) {
                std::cout << "No new monitoring events.\n";
            } else {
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
        } else if (cmd == "hold" && tokens.size() >= 2) {
            int id = std::stoi(tokens[1]);
            std::cout << (engine.hold_job(id) ? "Job placed on HOLD.\n" : "Failed to hold job (must be IDLE).\n");
        } else if (cmd == "release" && tokens.size() >= 2) {
            int id = std::stoi(tokens[1]);
            std::cout << (engine.release_job(id)
                              ? "Job released to IDLE.\n"
                              : "Failed to release job (must be HELD).\n");
        } else if (cmd == "cancel" && tokens.size() >= 2) {
            int id = std::stoi(tokens[1]);
            std::cout << (engine.cancel_job(id) ? "Cancel requested.\n" : "Failed to cancel job.\n");
        } else if (cmd == "drain" && tokens.size() >= 2) {
            int nid = std::stoi(tokens[1]);
            std::cout << (engine.set_node_state(nid, NodeState::DRAINING)
                              ? "Node set to DRAINING.\n"
                              : "Node not found.\n");
        } else if (cmd == "ready" && tokens.size() >= 2) {
            int nid = std::stoi(tokens[1]);
            std::cout << (engine.set_node_state(nid, NodeState::READY) ? "Node set to READY.\n" : "Node not found.\n");
        } else if (cmd == "down" && tokens.size() >= 2) {
            int nid = std::stoi(tokens[1]);
            std::cout << (engine.set_node_state(nid, NodeState::DOWN) ? "Node set to DOWN.\n" : "Node not found.\n");
        } else if (cmd == "policy" && tokens.size() >= 2) {
            const std::string& p = tokens[1];
            if (p == "first_fit") engine.set_policy(SchedulingPolicy::FIRST_FIT);
            else if (p == "best_fit") engine.set_policy(SchedulingPolicy::BEST_FIT);
            else if (p == "least_loaded") engine.set_policy(SchedulingPolicy::LEAST_LOADED);
            else std::cout << "Unknown policy. Use: first_fit | best_fit | least_loaded\n";
        } else if (cmd == "stats") {
            print_stats(engine);
        } else if (cmd == "save") {
            std::string prefix = (tokens.size() >= 2) ? tokens[1] : "aegis_state";
            std::cout << (engine.save_state(prefix) ? "Saved state to " + prefix + ".*\n" : "Failed to save state.\n");
        } else if (cmd == "load") {
            std::string prefix = (tokens.size() >= 2) ? tokens[1] : "aegis_state";
            std::cout << (engine.load_state(prefix)
                              ? "Loaded state from " + prefix + ".*\n"
                              : "Failed to load state.\n");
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
