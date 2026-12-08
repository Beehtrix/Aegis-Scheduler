#include "recovery_manager.h"
#include <algorithm>
#include <sstream>

RecoveryRecord RecoveryManager::diagnose_and_recover(const std::shared_ptr<Job>& job,
                                                       JobQueue& queue) const {
    if (!job) {
        return RecoveryRecord{-1, FailureType::NONE, RecoveryDisposition::NONE, 0, "Invalid job pointer"};
    }

    const FailureInfo fi = job->get_failure_info();
    JobState state = job->get_state();

    if (state == JobState::FAILED) {
        return RecoveryRecord{
            job->get_id(),
            fi.type,
            RecoveryDisposition::UNRECOVERABLE,
            job->get_retry_count(),
            "Terminal application failure (" + fi.reason + "); not eligible for auto-retry"
        };
    }

    if (state != JobState::HELD) {
        return RecoveryRecord{
            job->get_id(),
            fi.type,
            RecoveryDisposition::NONE,
            job->get_retry_count(),
            "Job is not in HELD or FAILED state"
        };
    }

    // Job is in HELD quarantine; diagnose based on FailureType
    switch (fi.type) {
        case FailureType::TIMEOUT: {
            if (!job->can_retry()) {
                return RecoveryRecord{
                    job->get_id(),
                    fi.type,
                    RecoveryDisposition::KEPT_HELD,
                    job->get_retry_count(),
                    "Timeout retry budget exhausted (" + std::to_string(job->get_max_retries()) + " max retries)"
                };
            }

            int64_t old_limit = job->get_time_limit_ms();
            int64_t new_limit = (old_limit > 0) ? (old_limit * 2) : 2000;
            job->set_time_limit_ms(new_limit);

            if (job->prepare_retry()) {
                queue.submit(job);
                std::ostringstream oss;
                oss << "Bumped wall-clock time limit from " << old_limit
                    << "ms to " << new_limit << "ms and re-queued";
                return RecoveryRecord{
                    job->get_id(),
                    fi.type,
                    RecoveryDisposition::RETRIED_WITH_TIME_BUMP,
                    job->get_retry_count(),
                    oss.str()
                };
            }
            break;
        }

        case FailureType::SYSTEM_ERROR: {
            if (!job->can_retry()) {
                return RecoveryRecord{
                    job->get_id(),
                    fi.type,
                    RecoveryDisposition::KEPT_HELD,
                    job->get_retry_count(),
                    "System error retry budget exhausted"
                };
            }

            if (job->prepare_retry()) {
                queue.submit(job);
                return RecoveryRecord{
                    job->get_id(),
                    fi.type,
                    RecoveryDisposition::RETRIED,
                    job->get_retry_count(),
                    "Transient system error cleared; released and re-queued"
                };
            }
            break;
        }

        case FailureType::EXECUTION_ERROR: {
            return RecoveryRecord{
                job->get_id(),
                fi.type,
                RecoveryDisposition::KEPT_HELD,
                job->get_retry_count(),
                "Execution environment fault (" + fi.reason + "); requires operator intervention"
            };
        }

        default:
            break;
    }

    return RecoveryRecord{
        job->get_id(),
        fi.type,
        RecoveryDisposition::KEPT_HELD,
        job->get_retry_count(),
        "Retained in HELD state"
    };
}

std::vector<RecoveryRecord> RecoveryManager::process_held_jobs(
    std::vector<std::shared_ptr<Job>>& held_jobs,
    JobQueue& queue) const {

    std::vector<RecoveryRecord> records;
    std::vector<int> released_ids;

    for (const auto& job : held_jobs) {
        if (!job) {
            continue;
        }
        RecoveryRecord rec = diagnose_and_recover(job, queue);
        if (rec.disposition == RecoveryDisposition::RETRIED ||
            rec.disposition == RecoveryDisposition::RETRIED_WITH_TIME_BUMP) {
            released_ids.push_back(job->get_id());
        }
        records.push_back(std::move(rec));
    }

    if (!released_ids.empty()) {
        held_jobs.erase(
            std::remove_if(
                held_jobs.begin(),
                held_jobs.end(),
                [&released_ids](const std::shared_ptr<Job>& j) {
                    return std::find(released_ids.begin(), released_ids.end(), j->get_id()) != released_ids.end();
                }
            ),
            held_jobs.end()
        );
    }

    return records;
}
