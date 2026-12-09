#include "state_store.h"
#include "cluster_engine.h"
#include "test_common.h"
#include <cstdio>
#include <iostream>

int main() {
    const std::string prefix = "/tmp/aegis_test_state";

    // 1. Save profiler stats & jobs via ClusterEngine
    {
        ClusterEngine engine(SchedulingPolicy::BEST_FIT);
        engine.init_default_cluster(false);

        int j1 = engine.submit_job(
            "alice", "/bin/echo", {"hello", "world"},
            2, 1024, 0, 20, 1500, 1, "local", {"hwloc"});
        int j2 = engine.submit_job("bob", "/bin/sleep", {"2"}, 1, 512, 0, 10, 500, 2);
        engine.hold_job(j2);
        AEGIS_CHECK(j1 == 1 && j2 == 2);

        // Record profiler telemetry via StateStore directly
        WorkloadProfiler prof;
        WorkloadStats st;
        st.total_runs = 3;
        st.completions = 2;
        st.timeouts = 1;
        st.ema_runtime_ms = 900.0;
        st.max_runtime_ms = 1100;
        prof.import_stats("/bin/sleep", st);

        AEGIS_CHECK(StateStore::save_profiler(prefix + ".profiler", prof.get_all_stats()));
        AEGIS_CHECK(StateStore::save_jobs(prefix + ".jobs", engine.get_all_jobs()));
    }

    // 2. Load into a fresh ClusterEngine and verify restoration
    {
        ClusterEngine restored(SchedulingPolicy::BEST_FIT);
        restored.init_default_cluster(false);
        AEGIS_CHECK(restored.load_state(prefix));

        auto jobs = restored.get_all_jobs();
        AEGIS_CHECK(jobs.size() == 2);
        AEGIS_CHECK(jobs[0]->get_state() == JobState::IDLE);
        AEGIS_CHECK(jobs[0]->get_arguments().size() == 2);
        AEGIS_CHECK(jobs[0]->get_required_partition() == "local");
        AEGIS_CHECK(jobs[1]->get_state() == JobState::HELD);
        AEGIS_CHECK(restored.pending_count() == 1);
        AEGIS_CHECK(restored.held_count() == 1);

        auto snap = restored.get_profiler_snapshot();
        AEGIS_CHECK(snap.count("/bin/sleep") == 1);
        AEGIS_CHECK(snap["/bin/sleep"].timeouts == 1);
        AEGIS_CHECK(snap["/bin/sleep"].max_runtime_ms == 1100);
    }

    // Cleanup temp files
    std::remove((prefix + ".profiler").c_str());
    std::remove((prefix + ".jobs").c_str());

    std::cout << "test_persistence passed\n";
    return 0;
}
