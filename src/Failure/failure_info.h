#pragma once

#include <string>

/**
 * @brief Categorizes why a job failed or was halted.
 * 
 * Modeled after Slurm job termination reasons and HTCondor HoldReason codes:
 * - NONE: No failure recorded.
 * - APPLICATION_ERROR: Process ran to completion but returned non-zero exit code (e.g., exit(1)).
 * - CRASH_SIGNAL: Process was terminated by an unhandled signal (e.g., SIGSEGV, SIGFPE, SIGABRT).
 * - EXECUTION_ERROR: Binary could not be executed (e.g. ENOENT not found, EACCES permission denied).
 * - TIMEOUT: Process exceeded allotted wall-clock runtime limit.
 * - SYSTEM_ERROR: Operating system or infrastructure fault (fork failure, waitpid error).
 */
enum class FailureType {
    NONE,
    APPLICATION_ERROR,
    CRASH_SIGNAL,
    EXECUTION_ERROR,
    TIMEOUT,
    SYSTEM_ERROR
};

inline std::string to_string(FailureType type) {
    switch (type) {
        case FailureType::NONE:              return "NONE";
        case FailureType::APPLICATION_ERROR: return "APPLICATION_ERROR";
        case FailureType::CRASH_SIGNAL:      return "CRASH_SIGNAL";
        case FailureType::EXECUTION_ERROR:   return "EXECUTION_ERROR";
        case FailureType::TIMEOUT:           return "TIMEOUT";
        case FailureType::SYSTEM_ERROR:      return "SYSTEM_ERROR";
    }
    return "UNKNOWN";
}

/**
 * @brief Diagnostic information associated with a job failure.
 * 
 * Similar to HTCondor ClassAd attributes:
 * - HoldReason
 * - HoldReasonCode
 * - ExitCode / ExitSignal
 */
struct FailureInfo {
    FailureType type;
    int exit_code;
    int signal_number;
    std::string reason;

    FailureInfo()
        : type(FailureType::NONE),
          exit_code(-1),
          signal_number(-1),
          reason("") {}

    FailureInfo(FailureType t, int code, int sig, std::string r)
        : type(t), exit_code(code), signal_number(sig), reason(std::move(r)) {}

    bool has_failed() const {
        return type != FailureType::NONE;
    }
};
