#include "failure_detector.h"
#include "recovery_manager.h"
#include "test_common.h"
#include <csignal>
#include <iostream>
#include <memory>

int main() {
    // 1. FailureDetector classification
    auto clean = FailureDetector::classify_process_exit(0, -1);
    AEGIS_CHECK(clean.type == FailureType::NONE);
    AEGIS_CHECK(!clean.has_failed());

    auto not_found = FailureDetector::classify_process_exit(127, -1);
    AEGIS_CHECK(not_found.type == FailureType::EXECUTION_ERROR);
    AEGIS_CHECK(FailureDetector::should_hold(not_found.type));

    auto perm_denied = FailureDetector::classify_process_exit(126, -1);
    AEGIS_CHECK(perm_denied.type == FailureType::EXECUTION_ERROR);
    AEGIS_CHECK(FailureDetector::should_hold(perm_denied.type));

    auto app_err = FailureDetector::classify_process_exit(2, -1);
    AEGIS_CHECK(app_err.type == FailureType::APPLICATION_ERROR);
    AEGIS_CHECK(!FailureDetector::should_hold(app_err.type));

    auto segfault = FailureDetector::classify_process_exit(128 + SIGSEGV, SIGSEGV);
    AEGIS_CHECK(segfault.type == FailureType::CRASH_SIGNAL);
    AEGIS_CHECK(!FailureDetector::should_hold(segfault.type));

    auto timeout = FailureDetector::classify_process_exit(137, SIGKILL, true);
    AEGIS_CHECK(timeout.type == FailureType::TIMEOUT);
    AEGIS_CHECK(FailureDetector::should_hold(timeout.type));

    // 2. RecoveryManager policies
    RecoveryManager rm;
    JobQueue queue;

    // Case A: TIMEOUT with retry budget -> RETRIED_WITH_TIME_BUMP and re-queued
    auto j_timeout = std::make_shared<Job>(1, "alice", "/bin/sleep", std::vector<std::string>{"1"}, 1, 512, 10, 500, 1);
    j_timeout->record_launch(101, 1);
    j_timeout->record_hold(timeout);

    std::vector<std::shared_ptr<Job>> held = {j_timeout};
    auto recs = rm.process_held_jobs(held, queue);
    AEGIS_CHECK(recs.size() == 1);
    AEGIS_CHECK(recs[0].diagnosed_failure == FailureType::TIMEOUT);
    AEGIS_CHECK(recs[0].disposition == RecoveryDisposition::RETRIED_WITH_TIME_BUMP);
    AEGIS_CHECK(j_timeout->get_time_limit_ms() == 1000);
    AEGIS_CHECK(j_timeout->get_state() == JobState::IDLE);
    AEGIS_CHECK(held.empty());
    AEGIS_CHECK(queue.size() == 1);

    // Case B: Second TIMEOUT after retry budget exhausted -> KEPT_HELD
    queue.pop();
    j_timeout->record_launch(102, 1);
    j_timeout->record_hold(timeout);
    held.push_back(j_timeout);
    recs = rm.process_held_jobs(held, queue);
    AEGIS_CHECK(recs[0].disposition == RecoveryDisposition::KEPT_HELD);
    AEGIS_CHECK(j_timeout->get_state() == JobState::HELD);
    AEGIS_CHECK(queue.empty());

    // Case C: EXECUTION_ERROR -> KEPT_HELD immediately
    auto j_exec_err = std::make_shared<Job>(2, "bob", "/no/such/bin", std::vector<std::string>{}, 1, 512, 10, 0, 3);
    j_exec_err->record_launch(103, 1);
    j_exec_err->record_hold(not_found);
    auto rec_exec = rm.diagnose_and_recover(j_exec_err, queue);
    AEGIS_CHECK(rec_exec.disposition == RecoveryDisposition::KEPT_HELD);
    AEGIS_CHECK(j_exec_err->get_state() == JobState::HELD);

    // Case D: APPLICATION_ERROR -> UNRECOVERABLE
    auto j_app_err = std::make_shared<Job>(3, "carol", "/bin/false", std::vector<std::string>{}, 1, 512, 10);
    j_app_err->record_launch(104, 1);
    j_app_err->record_failure(app_err);
    auto rec_app = rm.diagnose_and_recover(j_app_err, queue);
    AEGIS_CHECK(rec_app.disposition == RecoveryDisposition::UNRECOVERABLE);

    std::cout << "test_failure_recovery passed\n";
    return 0;
}
