#include "state_store.h"
#include <fstream>
#include <sstream>

namespace {

std::string join_vec(const std::vector<std::string>& v, char delim) {
    std::ostringstream oss;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i > 0) oss << delim;
        oss << v[i];
    }
    return oss.str();
}

std::vector<std::string> split_vec(const std::string& s, char delim) {
    std::vector<std::string> out;
    if (s.empty() || s == "-") return out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, delim)) {
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

JobState parse_job_state(const std::string& s) {
    if (s == "IDLE")      return JobState::IDLE;
    if (s == "RUNNING")   return JobState::RUNNING;
    if (s == "COMPLETED") return JobState::COMPLETED;
    if (s == "FAILED")    return JobState::FAILED;
    if (s == "HELD")      return JobState::HELD;
    if (s == "CANCELED")  return JobState::CANCELED;
    return JobState::IDLE;
}

} // namespace

bool StateStore::save_profiler(const std::string& path,
                               const std::unordered_map<std::string, WorkloadStats>& stats) {
    std::ofstream out(path);
    if (!out.is_open()) return false;

    for (const auto& [exec, st] : stats) {
        out << exec << '\t'
            << st.total_runs << '\t'
            << st.completions << '\t'
            << st.failures << '\t'
            << st.timeouts << '\t'
            << st.ema_runtime_ms << '\t'
            << st.max_runtime_ms << '\n';
    }
    return true;
}

bool StateStore::load_profiler(const std::string& path,
                               WorkloadProfiler& profiler) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string exec;
        WorkloadStats st;
        if (std::getline(ss, exec, '\t') &&
            (ss >> st.total_runs >> st.completions >> st.failures
                >> st.timeouts >> st.ema_runtime_ms >> st.max_runtime_ms)) {
            profiler.import_stats(exec, st);
        }
    }
    return true;
}

bool StateStore::save_jobs(const std::string& path,
                           const std::vector<std::shared_ptr<Job>>& jobs) {
    std::ofstream out(path);
    if (!out.is_open()) return false;

    for (const auto& j : jobs) {
        if (!j) continue;
        std::string part = j->get_required_partition().empty() ? "-" : j->get_required_partition();
        std::string feats = j->get_required_features().empty() ? "-" : join_vec(j->get_required_features(), ',');
        std::string args = j->get_arguments().empty() ? "-" : join_vec(j->get_arguments(), '|');

        out << j->get_id() << '\t'
            << j->get_owner() << '\t'
            << j->get_executable() << '\t'
            << args << '\t'
            << j->get_requested_cpus() << '\t'
            << j->get_requested_memory() << '\t'
            << j->get_requested_gpus() << '\t'
            << j->get_priority() << '\t'
            << j->get_time_limit_ms() << '\t'
            << j->get_max_retries() << '\t'
            << to_string(j->get_state()) << '\t'
            << part << '\t'
            << feats << '\n';
    }
    return true;
}

std::vector<std::shared_ptr<Job>> StateStore::load_jobs(const std::string& path) {
    std::vector<std::shared_ptr<Job>> jobs;
    std::ifstream in(path);
    if (!in.is_open()) return jobs;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::vector<std::string> cols;
        std::stringstream ss(line);
        std::string col;
        while (std::getline(ss, col, '\t')) {
            cols.push_back(col);
        }
        if (cols.size() < 13) continue;

        int id = std::stoi(cols[0]);
        const std::string& owner = cols[1];
        const std::string& exec = cols[2];
        auto args = split_vec(cols[3], '|');
        int cpus = std::stoi(cols[4]);
        int mem = std::stoi(cols[5]);
        int gpus = std::stoi(cols[6]);
        int pri = std::stoi(cols[7]);
        int64_t limit_ms = std::stoll(cols[8]);
        int max_retries = std::stoi(cols[9]);
        JobState st = parse_job_state(cols[10]);
        std::string part = (cols[11] == "-") ? "" : cols[11];
        auto feats = split_vec(cols[12], ',');

        auto job = std::make_shared<Job>(
            id, owner, exec, args, cpus, mem, pri,
            limit_ms, max_retries, gpus, part, feats
        );
        // Restore non-IDLE states cleanly (RUNNING on restart becomes IDLE for re-dispatch)
        if (st == JobState::HELD) {
            job->hold();
        } else if (st == JobState::COMPLETED) {
            job->mark_running();
            job->mark_completed();
        } else if (st == JobState::FAILED) {
            job->mark_running();
            job->mark_failed();
        } else if (st == JobState::CANCELED) {
            job->cancel();
        }
        jobs.push_back(job);
    }
    return jobs;
}
