#include "aegis_tui.h"
#include <ncurses.h>
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <thread>

namespace {

class NcursesSession {
public:
    NcursesSession() {
        initscr();
        cbreak();
        noecho();
        keypad(stdscr, TRUE);
        nodelay(stdscr, TRUE);
        curs_set(0);
        if (has_colors()) {
            start_color();
            use_default_colors();
            init_pair(1, COLOR_CYAN, -1);    // Header / IDLE
            init_pair(2, COLOR_GREEN, -1);   // READY / RUNNING / COMPLETED
            init_pair(3, COLOR_YELLOW, -1);  // HELD / DRAINING
            init_pair(4, COLOR_RED, -1);     // FAILED / DOWN
            init_pair(5, COLOR_MAGENTA, -1); // Topology / Profiler
            init_pair(6, COLOR_BLACK, COLOR_CYAN); // Title bar
        }
    }

    ~NcursesSession() {
        endwin();
    }

    NcursesSession(const NcursesSession&) = delete;
    NcursesSession& operator=(const NcursesSession&) = delete;
};

std::string format_bar(int used, int total, int width) {
    if (width < 4) width = 4;
    if (total <= 0) {
        return "[" + std::string(width - 2, '-') + "]";
    }
    double ratio = std::clamp(static_cast<double>(used) / static_cast<double>(total), 0.0, 1.0);
    int filled = static_cast<int>(ratio * (width - 2));
    std::string bar = "[";
    bar.append(filled, '|');
    bar.append((width - 2) - filled, '.');
    bar += "]";
    return bar;
}

int color_for_job_state(JobState st) {
    switch (st) {
        case JobState::IDLE:      return 1;
        case JobState::RUNNING:   return 2;
        case JobState::COMPLETED: return 2;
        case JobState::HELD:      return 3;
        case JobState::FAILED:    return 4;
        case JobState::CANCELED:  return 4;
    }
    return 0;
}

int color_for_node_state(NodeState st) {
    switch (st) {
        case NodeState::READY:    return 2;
        case NodeState::DRAINING: return 3;
        case NodeState::DOWN:     return 4;
    }
    return 0;
}

std::string policy_name(SchedulingPolicy p) {
    switch (p) {
        case SchedulingPolicy::FIRST_FIT:    return "FIRST_FIT";
        case SchedulingPolicy::BEST_FIT:     return "BEST_FIT";
        case SchedulingPolicy::LEAST_LOADED: return "LEAST_LOADED";
    }
    return "UNKNOWN";
}

} // namespace

void AegisTUI::run(ClusterEngine& engine, std::size_t hpx_worker_threads) {
    NcursesSession session;

    bool paused = false;
    bool running = true;
    int demo_counter = 1;
    auto last_tick = std::chrono::steady_clock::now();

    while (running) {
        int ch = getch();
        switch (ch) {
            case 'q':
            case 'Q':
                running = false;
                break;
            case ' ':
                paused = !paused;
                break;
            case 'n':
            case 'N':
                engine.schedule_and_launch_step(1000);
                engine.poll_and_recover_step();
                break;
            case 'p':
            case 'P': {
                auto cur = engine.get_policy();
                SchedulingPolicy next = (cur == SchedulingPolicy::FIRST_FIT) ? SchedulingPolicy::BEST_FIT :
                                        (cur == SchedulingPolicy::BEST_FIT)  ? SchedulingPolicy::LEAST_LOADED :
                                                                               SchedulingPolicy::FIRST_FIT;
                engine.set_policy(next);
                break;
            }
            case 'r':
            case 'R':
                engine.release_all_held();
                break;
            case 'd':
            case 'D': {
                auto nodes = engine.get_nodes();
                if (!nodes.empty()) {
                    NodeState next = (nodes[0]->get_state() == NodeState::READY)
                                         ? NodeState::DRAINING
                                         : NodeState::READY;
                    engine.set_node_state(nodes[0]->get_id(), next);
                }
                break;
            }
            case 's':
            case 'S': {
                std::string msg = "Aegis TUI job #" + std::to_string(demo_counter++);
                engine.submit_job("tui-user", "/bin/sleep", {"1"}, 1, 512, 0, 20, 3000, 1);
                break;
            }
            case 't':
            case 'T':
                engine.submit_job("tui-user", "/bin/sleep", {"1"}, 1, 512, 0, 25, 450, 2);
                break;
            default:
                break;
        }

        auto now = std::chrono::steady_clock::now();
        if (!paused && std::chrono::duration_cast<std::chrono::milliseconds>(now - last_tick).count() >= 250) {
            engine.schedule_and_launch_step(1000);
            engine.poll_and_recover_step();
            last_tick = now;
        }

        int max_y = 0, max_x = 0;
        getmaxyx(stdscr, max_y, max_x);
        erase();

        // 1. Top Header Bar
        attron(COLOR_PAIR(6) | A_BOLD);
        mvhline(0, 0, ' ', max_x);
        std::ostringstream hdr;
        hdr << " AEGIS SCHEDULER (HPX) | Threads: " << hpx_worker_threads
            << " | Policy: " << policy_name(engine.get_policy())
            << " | Mode: " << (paused ? "PAUSED" : "LIVE")
            << " | Q:" << engine.pending_count()
            << " Run:" << engine.active_count()
            << " Held:" << engine.held_count();
        mvaddnstr(0, 0, hdr.str().c_str(), max_x - 1);
        attroff(COLOR_PAIR(6) | A_BOLD);

        int row = 2;

        // 2. hwloc Hardware Topology Summary
        HardwareTopology topo = engine.get_topology();
        attron(COLOR_PAIR(5) | A_BOLD);
        mvaddnstr(row++, 1, "=== Hardware Topology (hwloc) ===", max_x - 2);
        attroff(COLOR_PAIR(5) | A_BOLD);

        std::ostringstream topo_line1;
        topo_line1 << "Host: " << topo.hostname << " (" << topo.architecture << ")"
                   << " | Sockets: " << topo.packages
                   << " | NUMA: " << topo.numa_nodes
                   << " | Cores: " << topo.physical_cores
                   << " | PUs: " << topo.logical_pus
                   << " | RAM: " << topo.total_memory_mb << " MB";
        mvaddnstr(row++, 2, topo_line1.str().c_str(), max_x - 3);

        if (!topo.caches.empty()) {
            std::ostringstream cache_line;
            cache_line << "Caches: ";
            for (size_t i = 0; i < topo.caches.size(); ++i) {
                if (i > 0) cache_line << " | ";
                cache_line << "L" << topo.caches[i].level << "d x" << topo.caches[i].count
                           << " (" << topo.caches[i].size_kb << " KB)";
            }
            mvaddnstr(row++, 2, cache_line.str().c_str(), max_x - 3);
        }

        row++;

        // 3. Compute Nodes & Resource Bars
        attron(COLOR_PAIR(1) | A_BOLD);
        mvaddnstr(row++, 1, "=== Compute Nodes & Consumable Resources ===", max_x - 2);
        attroff(COLOR_PAIR(1) | A_BOLD);

        auto nodes = engine.get_nodes();
        for (const auto& node : nodes) {
            if (row >= max_y - 8) break;
            const Resource& res = node->get_resource();
            int n_col = color_for_node_state(node->get_state());

            std::ostringstream nhead;
            nhead << "[" << node->get_id() << "] " << std::left << std::setw(14) << node->get_name()
                  << " (" << node->get_partition() << ") ";
            mvaddnstr(row, 2, nhead.str().c_str(), max_x - 3);

            int col_pos = 2 + static_cast<int>(nhead.str().size());
            attron(COLOR_PAIR(n_col) | A_BOLD);
            mvaddnstr(row, col_pos, to_string(node->get_state()).c_str(), max_x - col_pos - 1);
            attroff(COLOR_PAIR(n_col) | A_BOLD);

            col_pos += 10;
            std::ostringstream bars;
            bars << "CPU " << format_bar(res.get_allocated_cpus(), res.get_total_cpus(), 12)
                 << " " << res.get_allocated_cpus() << "/" << res.get_total_cpus()
                 << "  MEM " << format_bar(res.get_allocated_memory(), res.get_total_memory(), 12)
                 << " " << res.get_allocated_memory() << "/" << res.get_total_memory() << "MB";
            if (res.get_total_gpus() > 0) {
                bars << "  GPU " << format_bar(res.get_allocated_gpus(), res.get_total_gpus(), 6)
                     << " " << res.get_allocated_gpus() << "/" << res.get_total_gpus();
            }
            if (col_pos < max_x - 2) {
                mvaddnstr(row, col_pos, bars.str().c_str(), max_x - col_pos - 1);
            }
            row++;
        }

        row++;

        // 4. Jobs Table
        int log_height = std::max(5, (max_y - row) / 3);
        int job_table_bottom = max_y - log_height - 2;

        attron(COLOR_PAIR(1) | A_BOLD);
        mvaddnstr(row++, 1, "=== Job Lifecycle Queue & Active Workloads ===", max_x - 2);
        attroff(COLOR_PAIR(1) | A_BOLD);

        if (row < job_table_bottom) {
            attron(A_BOLD);
            mvaddnstr(row++, 2,
                      "ID   OWNER     PRI  CPU/MEM/GPU    STATE      PID     NODE  TIME(ms)  RETRY  COMMAND",
                      max_x - 3);
            attroff(A_BOLD);
        }

        auto jobs = engine.get_all_jobs();
        size_t start_idx = 0;
        size_t avail_rows = (job_table_bottom > row) ? static_cast<size_t>(job_table_bottom - row) : 0;
        if (jobs.size() > avail_rows && avail_rows > 0) {
            start_idx = jobs.size() - avail_rows;
        }

        for (size_t i = start_idx; i < jobs.size() && row < job_table_bottom; ++i) {
            const auto& j = jobs[i];
            std::ostringstream req;
            req << j->get_requested_cpus() << "/" << j->get_requested_memory() << "M/" << j->get_requested_gpus();

            std::ostringstream prefix;
            prefix << std::left << std::setw(5) << j->get_id()
                   << std::setw(10) << j->get_owner().substr(0, 9)
                   << std::setw(5) << j->get_priority()
                   << std::setw(15) << req.str();
            mvaddnstr(row, 2, prefix.str().c_str(), max_x - 3);

            int st_col = 2 + static_cast<int>(prefix.str().size());
            int cpair = color_for_job_state(j->get_state());
            attron(COLOR_PAIR(cpair) | A_BOLD);
            std::ostringstream st_str;
            st_str << std::left << std::setw(11) << to_string(j->get_state());
            mvaddnstr(row, st_col, st_str.str().c_str(), max_x - st_col - 1);
            attroff(COLOR_PAIR(cpair) | A_BOLD);

            int rest_col = st_col + 11;
            std::ostringstream rest;
            rest << std::left << std::setw(8) << (j->get_pid() > 0 ? std::to_string(j->get_pid()) : "-")
                 << std::setw(6) << (j->get_assigned_node_id() > 0 ? std::to_string(j->get_assigned_node_id()) : "-")
                 << std::setw(10) << j->get_elapsed_time_ms()
                 << std::setw(7) << (std::to_string(j->get_retry_count()) + "/" + std::to_string(j->get_max_retries()))
                 << j->get_executable();
            if (j->get_failure_info().has_failed()) {
                rest << " [" << to_string(j->get_failure_info().type) << "]";
            }
            if (rest_col < max_x - 2) {
                mvaddnstr(row, rest_col, rest.str().c_str(), max_x - rest_col - 1);
            }
            row++;
        }

        // 5. Event, Recovery & Profiler Feed
        row = job_table_bottom;
        attron(COLOR_PAIR(1) | A_BOLD);
        mvaddnstr(row++, 1, "=== Event, Recovery & Profiler Feed ===", max_x - 2);
        attroff(COLOR_PAIR(1) | A_BOLD);

        size_t log_rows = (max_y - 1 > row) ? static_cast<size_t>(max_y - 1 - row) : 0;
        auto logs = engine.get_recent_logs(log_rows);
        for (const auto& line : logs) {
            if (row >= max_y - 1) break;
            mvaddnstr(row++, 2, line.c_str(), max_x - 3);
        }

        // 6. Footer Keybindings
        attron(COLOR_PAIR(6));
        mvhline(max_y - 1, 0, ' ', max_x);
        const char* footer =
            " [s] Sleep [t] Timeout [SPACE] Pause [n] Step [p] Policy [r] Release [d] Drain [q] Quit";
        mvaddnstr(max_y - 1, 0, footer, max_x - 1);
        attroff(COLOR_PAIR(6));

        refresh();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}
