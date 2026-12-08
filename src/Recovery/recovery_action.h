#pragma once

#include "failure_info.h"
#include <string>
#include <sstream>

/**
 * @brief Outcome of diagnosing a HELD or FAILED job in the recovery layer.
 * 
 * Modeled after HTCondor periodic_release / max_retries policies and
 * Slurm requeue / automated retry behavior:
 * - NONE: Job is not in a recoverable/failed state.
 * - RETRIED: Transient/system fault; job released back to IDLE and re-queued.
 * - RETRIED_WITH_TIME_BUMP: Timeout fault; time limit increased and job re-queued.
 * - KEPT_HELD: Environmental/config fault or retry budget exhausted; stays HELD.
 * - UNRECOVERABLE: Application-level fault (non-zero exit or crash signal); stays FAILED.
 */
enum class RecoveryDisposition {
    NONE,
    RETRIED,
    RETRIED_WITH_TIME_BUMP,
    KEPT_HELD,
    UNRECOVERABLE
};

inline std::string to_string(RecoveryDisposition disp) {
    switch (disp) {
        case RecoveryDisposition::NONE:                   return "NONE";
        case RecoveryDisposition::RETRIED:                return "RETRIED";
        case RecoveryDisposition::RETRIED_WITH_TIME_BUMP: return "RETRIED_WITH_TIME_BUMP";
        case RecoveryDisposition::KEPT_HELD:              return "KEPT_HELD";
        case RecoveryDisposition::UNRECOVERABLE:          return "UNRECOVERABLE";
    }
    return "UNKNOWN";
}

/**
 * @brief Audit record emitted by RecoveryManager after diagnosing a job.
 */
struct RecoveryRecord {
    int job_id;
    FailureType diagnosed_failure;
    RecoveryDisposition disposition;
    int attempt_number;
    std::string summary;

    std::string to_string_summary() const {
        std::ostringstream oss;
        oss << "[Recovery: " << to_string(disposition) << "] "
            << "Job ID: " << job_id << " | "
            << "Diagnosed: " << to_string(diagnosed_failure) << " | "
            << "Attempt: " << attempt_number << " | "
            << summary;
        return oss.str();
    }
};
