#include "job_queue.h"
#include "scheduler.h"
#include "test_common.h"
#include <iostream>
#include <memory>

int main() {
    // 1. JobQueue priority ordering + stable FIFO for equal priorities
    JobQueue q;
    auto j1 = std::make_shared<Job>(1, "u1", "/bin/true", std::vector<std::string>{}, 2, 1024, 10);
    auto j2 = std::make_shared<Job>(2, "u2", "/bin/true", std::vector<std::string>{}, 2, 1024, 50);
    auto j3 = std::make_shared<Job>(3, "u3", "/bin/true", std::vector<std::string>{}, 2, 1024, 50);
    auto j4 = std::make_shared<Job>(4, "u4", "/bin/true", std::vector<std::string>{}, 2, 1024, 5);

    q.submit(j1);
    q.submit(j2);
    q.submit(j3);
    q.submit(j4);

    AEGIS_CHECK(q.size() == 4);
    AEGIS_CHECK(q.pop()->get_id() == 2); // priority 50, submitted first
    AEGIS_CHECK(q.pop()->get_id() == 3); // priority 50, submitted second
    AEGIS_CHECK(q.pop()->get_id() == 1); // priority 10
    AEGIS_CHECK(q.pop()->get_id() == 4); // priority 5
    AEGIS_CHECK(q.empty());

    // 2. Scheduler BEST_FIT (bin-packing) vs LEAST_LOADED (spread)
    {
        auto small_node = std::make_shared<Node>(1, "small", 4, 4096);
        auto large_node = std::make_shared<Node>(2, "large", 16, 32768);

        Scheduler best_fit(SchedulingPolicy::BEST_FIT);
        best_fit.add_node(large_node); // registered first
        best_fit.add_node(small_node); // registered second

        JobQueue sq;
        auto fit_job = std::make_shared<Job>(10, "alice", "/bin/true", std::vector<std::string>{}, 2, 2048, 10);
        sq.submit(fit_job);

        auto allocs = best_fit.schedule_cycle(sq);
        AEGIS_CHECK(allocs.size() == 1);
        AEGIS_CHECK(allocs[0].node->get_id() == 1); // BEST_FIT picks small_node despite large_node being first
        AEGIS_CHECK(fit_job->get_state() == JobState::RUNNING);
        AEGIS_CHECK(sq.empty());
    }

    {
        auto node_a = std::make_shared<Node>(1, "node-a", 4, 4096);
        auto node_b = std::make_shared<Node>(2, "node-b", 16, 32768);

        Scheduler least_loaded(SchedulingPolicy::LEAST_LOADED);
        least_loaded.add_node(node_a);
        least_loaded.add_node(node_b);

        JobQueue sq;
        auto spread_job = std::make_shared<Job>(11, "bob", "/bin/true", std::vector<std::string>{}, 2, 2048, 10);
        sq.submit(spread_job);

        auto allocs = least_loaded.schedule_cycle(sq);
        AEGIS_CHECK(allocs.size() == 1);
        AEGIS_CHECK(allocs[0].node->get_id() == 2); // LEAST_LOADED picks node_b
    }

    // 3. GPU + Feature constraint filtering
    {
        auto cpu_node = std::make_shared<Node>(1, "cpu-01", 16, 32768, 0, "cpu");
        auto gpu_node = std::make_shared<Node>(2, "gpu-01", 8, 16384, 2, "gpu", std::vector<std::string>{"a100"});

        Scheduler sched(SchedulingPolicy::FIRST_FIT);
        sched.add_node(cpu_node);
        sched.add_node(gpu_node);

        JobQueue sq;
        auto ml_job = std::make_shared<Job>(
            12, "carol", "/bin/true", std::vector<std::string>{},
            4, 4096, 20, 0, 0, 1, "gpu", std::vector<std::string>{"a100"});
        auto unplaceable = std::make_shared<Job>(
            13, "dave", "/bin/true", std::vector<std::string>{},
            4, 4096, 10, 0, 0, 4, "gpu", std::vector<std::string>{});
        sq.submit(ml_job);
        sq.submit(unplaceable);

        auto allocs = sched.schedule_cycle(sq);
        AEGIS_CHECK(allocs.size() == 1);
        AEGIS_CHECK(allocs[0].job->get_id() == 12);
        AEGIS_CHECK(allocs[0].node->get_id() == 2);
        AEGIS_CHECK(sq.size() == 1); // job 13 remains pending
        AEGIS_CHECK(sq.peek()->get_id() == 13);
    }

    std::cout << "test_queue_scheduler passed\n";
    return 0;
}
