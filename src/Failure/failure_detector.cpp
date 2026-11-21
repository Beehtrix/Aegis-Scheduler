#include "failure_detector.h"
#include <sstream>
#include <cstring>
#include <csignal>

FailureInfo FailureDetector::classify_process_exit(int exit_code, int signal_number, bool is_timeout) {
    if (is_timeout) {
        return FailureInfo(
            FailureType::TIMEOUT,
            exit_code,
            signal_number,
            "Job exceeded allotted maximum runtime (wall-clock timeout)"
        );
    }

    if (signal_number > 0) {
        std::ostringstream oss;
        oss << "Process crashed with signal " << signal_number;
        #if defined(SIGSEGV)
        if (signal_number == SIGSEGV) oss << " (SIGSEGV: Segmentation fault)";
        #endif
        #if defined(SIGFPE)
        if (signal_number == SIGFPE) oss << " (SIGFPE: Floating-point exception)";
        #endif
        #if defined(SIGABRT)
        if (signal_number == SIGABRT) oss << " (SIGABRT: Aborted)";
        #endif
        #if defined(SIGKILL)
        if (signal_number == SIGKILL) oss << " (SIGKILL: Killed by OS or OOM killer)";
        #endif
        return FailureInfo(FailureType::CRASH_SIGNAL, exit_code, signal_number, oss.str());
    }

    if (exit_code == 127) {
        return FailureInfo(
            FailureType::EXECUTION_ERROR,
            exit_code,
            -1,
            "Executable file not found or failed to load (exit code 127)"
        );
    }

    if (exit_code == 126) {
        return FailureInfo(
            FailureType::EXECUTION_ERROR,
            exit_code,
            -1,
            "Permission denied attempting to run executable (exit code 126)"
        );
    }

    if (exit_code != 0) {
        std::ostringstream oss;
        oss << "Application completed with non-zero exit code: " << exit_code;
        return FailureInfo(FailureType::APPLICATION_ERROR, exit_code, -1, oss.str());
    }

    return FailureInfo(FailureType::NONE, 0, -1, "");
}

bool FailureDetector::should_hold(FailureType type) {
    switch (type) {
        case FailureType::EXECUTION_ERROR:
        case FailureType::TIMEOUT:
        case FailureType::SYSTEM_ERROR:
            // Infrastructure or configuration issues warrant HOLD for diagnosis/remediation
            return true;
        case FailureType::APPLICATION_ERROR:
        case FailureType::CRASH_SIGNAL:
        case FailureType::NONE:
            // Application bug or clean exit does not place job on hold
            return false;
    }
    return false;
}
