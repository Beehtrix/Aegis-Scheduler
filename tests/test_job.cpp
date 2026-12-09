#include "job.h"
#include "job_state.h"
#include "test_common.h"
#include <iostream>

int main() {
    // 1. Initial state is IDLE
    Job job(1, "alice", "/bin/echo", {"hi"}, 2, 1024, 10, 500, 2, 1, "gpu", {"avx512"});
    AEGIS_CHECK(job.get_state() == JobState::IDLE);
    AEGIS_CHECK(job.get_requested_gpus() == 1);
    AEGIS_CHECK(job.get_required_partition() == "gpu");
    AEGIS_CHECK(job.get_required_features().size() == 1);
    AEGIS_CHECK(job.get_retry_count() == 0);
    AEGIS_CHECK(job.get_max_retries() == 2);
    AEGIS_CHECK(job.can_retry());

    // 2. Valid transitions: IDLE -> HELD -> IDLE -> RUNNING -> COMPLETED
    AEGIS_CHECK(job.hold());
    AEGIS_CHECK(job.get_state() == JobState::HELD);
    AEGIS_CHECK(job.release());
    AEGIS_CHECK(job.get_state() == JobState::IDLE);
    AEGIS_CHECK(job.mark_running());
    AEGIS_CHECK(job.get_state() == JobState::RUNNING);
    AEGIS_CHECK(job.mark_completed());
    AEGIS_CHECK(job.get_state() == JobState::COMPLETED);

    // 3. Terminal state invariants: cannot transition out of COMPLETED/FAILED/CANCELED
    AEGIS_CHECK(is_terminal_state(JobState::COMPLETED));
    AEGIS_CHECK(!job.mark_running());
    AEGIS_CHECK(!job.hold());
    AEGIS_CHECK(!job.cancel());
    AEGIS_CHECK(job.get_state() == JobState::COMPLETED);

    // 4. Cancel from IDLE
    Job job2(2, "bob", "/bin/sleep", {"5"}, 1, 512, 5);
    AEGIS_CHECK(job2.cancel());
    AEGIS_CHECK(job2.get_state() == JobState::CANCELED);
    AEGIS_CHECK(!job2.mark_running());

    // 5. prepare_retry() resets runtime accounting and increments retry_count
    Job job3(3, "carol", "/bin/sleep", {"2"}, 1, 512, 5, 400, 1);
    job3.record_launch(12345, 1);
    AEGIS_CHECK(job3.get_state() == JobState::RUNNING);
    AEGIS_CHECK(job3.get_pid() == 12345);
    job3.record_hold(FailureInfo(FailureType::TIMEOUT, 137, 9, "Timeout"));
    AEGIS_CHECK(job3.get_state() == JobState::HELD);

    AEGIS_CHECK(job3.prepare_retry());
    AEGIS_CHECK(job3.get_state() == JobState::IDLE);
    AEGIS_CHECK(job3.get_retry_count() == 1);
    AEGIS_CHECK(job3.get_pid() == -1);
    AEGIS_CHECK(job3.get_assigned_node_id() == -1);
    AEGIS_CHECK(!job3.get_failure_info().has_failed());
    AEGIS_CHECK(!job3.can_retry()); // 1/1 used

    std::cout << "test_job passed\n";
    return 0;
}
