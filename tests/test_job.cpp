#include "job.h"
#include "job_state.h"
#include <cassert>
#include <iostream>

int main() {
    // 1. Initial state is IDLE
    Job job(1, "alice", "/bin/echo", {"hi"}, 2, 1024, 10, 500, 2, 1, "gpu", {"avx512"});
    assert(job.get_state() == JobState::IDLE);
    assert(job.get_requested_gpus() == 1);
    assert(job.get_required_partition() == "gpu");
    assert(job.get_required_features().size() == 1);
    assert(job.get_retry_count() == 0);
    assert(job.get_max_retries() == 2);
    assert(job.can_retry());

    // 2. Valid transitions: IDLE -> HELD -> IDLE -> RUNNING -> COMPLETED
    assert(job.hold());
    assert(job.get_state() == JobState::HELD);
    assert(job.release());
    assert(job.get_state() == JobState::IDLE);
    assert(job.mark_running());
    assert(job.get_state() == JobState::RUNNING);
    assert(job.mark_completed());
    assert(job.get_state() == JobState::COMPLETED);

    // 3. Terminal state invariants: cannot transition out of COMPLETED/FAILED/CANCELED
    assert(is_terminal_state(JobState::COMPLETED));
    assert(!job.mark_running());
    assert(!job.hold());
    assert(!job.cancel());
    assert(job.get_state() == JobState::COMPLETED);

    // 4. Cancel from IDLE
    Job job2(2, "bob", "/bin/sleep", {"5"}, 1, 512, 5);
    assert(job2.cancel());
    assert(job2.get_state() == JobState::CANCELED);
    assert(!job2.mark_running());

    // 5. prepare_retry() resets runtime accounting and increments retry_count
    Job job3(3, "carol", "/bin/sleep", {"2"}, 1, 512, 5, 400, 1);
    job3.record_launch(12345, 1);
    assert(job3.get_state() == JobState::RUNNING);
    assert(job3.get_pid() == 12345);
    job3.record_hold(FailureInfo(FailureType::TIMEOUT, 137, 9, "Timeout"));
    assert(job3.get_state() == JobState::HELD);

    assert(job3.prepare_retry());
    assert(job3.get_state() == JobState::IDLE);
    assert(job3.get_retry_count() == 1);
    assert(job3.get_pid() == -1);
    assert(job3.get_assigned_node_id() == -1);
    assert(!job3.get_failure_info().has_failed());
    assert(!job3.can_retry()); // 1/1 used

    std::cout << "test_job passed\n";
    return 0;
}
