#pragma once

#include "failure_info.h"
#include <string>

/**
 * @brief Analyzes low-level process termination status and classifies the failure.
 * 
 * In production HPC schedulers (Slurm and HTCondor):
 * - Exit code 127 from a launcher shell or exec indicates binary not found.
 * - Exit code 126 indicates executable permission denied.
 * - WIFSIGNALED indicates signals like SIGSEGV, SIGFPE, SIGKILL.
 * - Wall-clock tracking detects timeout expiration.
 * 
 * Evaluates whether a failure is infrastructure/environment-related
 * and should cause the job to enter HELD state for diagnosis vs standard FAILED.
 */
class FailureDetector {
public:
    FailureDetector() = default;

    /**
     * @brief Diagnoses exit code and signal from process termination.
     */
    static FailureInfo classify_process_exit(int exit_code, int signal_number, bool is_timeout = false);

    /**
     * @brief Determines whether this failure warrants placing the job on HOLD (quarantine)
     * rather than immediately marking it as terminal FAILED.
     * 
     * In HTCondor, execution environment failures (missing executable, bad permissions,
     * invalid inputs) put the job into HELD state so the user or admin can fix the issue.
     */
    static bool should_hold(FailureType type);
};
