#include "workload_profiler.h"
#include "scheduler.h"
#include "test_common.h"
#include <iostream>
#include <memory>

int main() {
    // 1. WorkloadProfiler online learning & proactive sizing
    WorkloadProfiler profiler(0.5);

    // Simulate a job that ran for 1000ms and completed
    Job prev(1, "alice", "/bin/sleep", {"1"}, 1, 512, 10, 1200, 1);
    prev.record_launch(100, 1);
    prev.record_completion(0);
    // Manually test with a job whose elapsed time is 0 or >0; record_outcome tracks stats
    profiler.record_outcome(prev);
    const WorkloadStats* st = profiler.get_stats("/bin/sleep");
    AEGIS_CHECK(st != nullptr);
    AEGIS_CHECK(st->total_runs == 1);
    AEGIS_CHECK(st->completions == 1);
    AEGIS_CHECK(st->failure_rate() == 0.0);

    // Record a timeout job to verify timeout count
    Job timed_out(2, "bob", "/bin/compute", {}, 1, 512, 10, 400, 1);
    timed_out.record_launch(101, 1);
    timed_out.record_hold(FailureInfo(FailureType::TIMEOUT, 137, 9, "Timeout"));
    profiler.record_outcome(timed_out);
    AEGIS_CHECK(profiler.get_stats("/bin/compute")->timeouts == 1);

    // 2. Priority aging in JobQueue
    JobQueue aq;
    auto low = std::make_shared<Job>(10, "u1", "/bin/true", std::vector<std::string>{}, 1, 512, 10);
    aq.submit(low);
    aq.age_jobs(5);
    AEGIS_CHECK(low->get_priority() == 15);

    // 3. EASY Backfilling in Scheduler
    auto node = std::make_shared<Node>(1, "n1", 4, 4096);
    node->allocate(2, 2048); // 2 CPUs, 2048 MB free

    Scheduler sched(SchedulingPolicy::FIRST_FIT);
    sched.add_node(node);

    JobQueue bq;
    // Head-of-line job requires 4 CPUs -> blocked
    auto big_head = std::make_shared<Job>(20, "alice", "/bin/true", std::vector<std::string>{}, 4, 2048, 100, 5000);
    // Small job with 400ms limit <= 500ms slack -> eligible for backfill
    auto small_fit = std::make_shared<Job>(21, "bob", "/bin/true", std::vector<std::string>{}, 1, 512, 50, 400);
    // Small job with 800ms limit > 500ms slack -> NOT eligible for backfill
    auto small_too_long = std::make_shared<Job>(22, "carol", "/bin/true", std::vector<std::string>{}, 1, 512, 40, 800);
    // Small job with unlimited time (0) -> NOT eligible for backfill
    auto small_unbounded = std::make_shared<Job>(23, "dave", "/bin/true", std::vector<std::string>{}, 1, 512, 30, 0);

    bq.submit(big_head);
    bq.submit(small_fit);
    bq.submit(small_too_long);
    bq.submit(small_unbounded);

    auto allocs = sched.schedule_cycle(bq, 500 /* slack_ms */);
    AEGIS_CHECK(allocs.size() == 1);
    AEGIS_CHECK(allocs[0].job->get_id() == 21);
    AEGIS_CHECK(bq.size() == 3); // big_head, small_too_long, small_unbounded remain queued

    std::cout << "test_profiler_backfill passed\n";
    return 0;
}
