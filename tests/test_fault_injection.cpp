#include "executor.h"
#include "job_monitor.h"
#include "scheduler.h"
#include "recovery_manager.h"
#include "test_common.h"
#include <chrono>
#include <csignal>
#include <iostream>
#include <memory>
#include <thread>

int main() {
    auto node = std::make_shared<Node>(1, "fault-node", 4, 8192);
    Scheduler scheduler;
    scheduler.add_node(node);
    Executor executor;

    // F2: Worker / child killed mid-execution via SIGKILL
    {
        JobQueue q;
        JobMonitor monitor;
        auto j_f2 = std::make_shared<Job>(1, "f2", "/bin/sleep", std::vector<std::string>{"5"}, 2, 2048, 10);
        q.submit(j_f2);

        auto allocs = scheduler.schedule_cycle(q);
        AEGIS_CHECK(allocs.size() == 1);
        auto lr = executor.launch(allocs[0]);
        AEGIS_CHECK(lr.success);
        monitor.track(allocs[0]);

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        kill(lr.pid, SIGKILL);

        int guard = 0;
        std::vector<MonitoringEvent> evs;
        while (monitor.has_active_jobs() && guard++ < 30) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            auto polled = monitor.poll();
            evs.insert(evs.end(), polled.begin(), polled.end());
        }

        AEGIS_CHECK(!monitor.has_active_jobs());
        AEGIS_CHECK(j_f2->get_state() == JobState::FAILED);
        AEGIS_CHECK(j_f2->get_failure_info().type == FailureType::CRASH_SIGNAL);
        AEGIS_CHECK(node->get_resource().get_available_cpus() == 4);
        AEGIS_CHECK(node->get_resource().get_available_memory() == 8192);
    }

    // F4: Zombie freeze (SIGSTOP past timeout) -> TIMEOUT -> HELD + resource reclamation
    {
        JobQueue q;
        JobMonitor monitor;
        auto j_f4 = std::make_shared<Job>(2, "f4", "/bin/sleep", std::vector<std::string>{"5"}, 2, 2048, 10, 120, 1);
        q.submit(j_f4);

        auto allocs = scheduler.schedule_cycle(q);
        AEGIS_CHECK(allocs.size() == 1);
        auto lr = executor.launch(allocs[0]);
        AEGIS_CHECK(lr.success);
        monitor.track(allocs[0]);

        // Freeze process with SIGSTOP
        kill(lr.pid, SIGSTOP);
        std::this_thread::sleep_for(std::chrono::milliseconds(160));

        auto evs = monitor.poll();
        AEGIS_CHECK(evs.size() == 1);
        AEGIS_CHECK(evs[0].type == MonitoringEventType::TIMEOUT);
        AEGIS_CHECK(j_f4->get_state() == JobState::HELD);
        AEGIS_CHECK(node->get_resource().get_available_cpus() == 4);
    }

    // F8: Slow, not dead (SIGSTOP briefly below timeout, then SIGCONT) -> COMPLETED
    {
        JobQueue q;
        JobMonitor monitor;
        auto j_f8 = std::make_shared<Job>(3, "f8", "/bin/sleep", std::vector<std::string>{"0.1"}, 1, 1024, 10, 1500, 0);
        q.submit(j_f8);

        auto allocs = scheduler.schedule_cycle(q);
        AEGIS_CHECK(allocs.size() == 1);
        auto lr = executor.launch(allocs[0]);
        AEGIS_CHECK(lr.success);
        monitor.track(allocs[0]);

        kill(lr.pid, SIGSTOP);
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        kill(lr.pid, SIGCONT);

        int guard = 0;
        while (monitor.has_active_jobs() && guard++ < 50) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            monitor.poll();
        }
        AEGIS_CHECK(j_f8->get_state() == JobState::COMPLETED);
        AEGIS_CHECK(node->get_resource().get_available_cpus() == 4);
    }

    // F9: Stale epoch commit fence rejects abandoned dispatch without corrupting active epoch
    {
        JobQueue q;
        JobMonitor monitor;
        auto j_f9 = std::make_shared<Job>(4, "f9", "/bin/true", std::vector<std::string>{}, 1, 1024, 10, 0, 1);
        q.submit(j_f9);

        auto allocs = scheduler.schedule_cycle(q);
        AEGIS_CHECK(allocs.size() == 1);
        auto lr1 = executor.launch(allocs[0]);
        AEGIS_CHECK(lr1.success);
        uint64_t stale_epoch = j_f9->get_dispatch_epoch();
        AEGIS_CHECK(stale_epoch == 1);

        // Simulate job being retried onto a newer epoch (epoch 2) while epoch 1 tracker is still in monitor
        monitor.track(j_f9, node, stale_epoch);
        // Manually advance job through HELD -> IDLE -> epoch 2 RUNNING
        j_f9->record_hold(FailureInfo(FailureType::TIMEOUT, 137, 9, "Timeout"));
        AEGIS_CHECK(j_f9->prepare_retry());
        q.submit(j_f9);
        auto allocs2 = scheduler.schedule_cycle(q);
        AEGIS_CHECK(allocs2.size() == 1);
        auto lr2 = executor.launch(allocs2[0]);
        AEGIS_CHECK(lr2.success);
        uint64_t active_epoch = j_f9->get_dispatch_epoch();
        AEGIS_CHECK(active_epoch == 2);
        monitor.track(j_f9, node, active_epoch);

        int fenced_count = 0;
        int completed_count = 0;
        int guard = 0;
        while (monitor.has_active_jobs() && guard++ < 40) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            auto evs = monitor.poll();
            for (const auto& ev : evs) {
                if (ev.type == MonitoringEventType::FENCED) ++fenced_count;
                if (ev.type == MonitoringEventType::COMPLETED) ++completed_count;
            }
        }

        AEGIS_CHECK(fenced_count == 1);
        AEGIS_CHECK(completed_count == 1);
        AEGIS_CHECK(j_f9->get_state() == JobState::COMPLETED);
        // Note: node had 2 allocations in this simulated double-dispatch; after 1 active release, 3/4 CPUs free
        // Verify stale epoch did NOT double-release
        AEGIS_CHECK(node->get_resource().get_available_cpus() == 3);
    }

    std::cout << "test_fault_injection passed\n";
    return 0;
}
