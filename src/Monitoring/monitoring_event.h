#pragma once

#include "failure_info.h"
#include <string>
#include <sstream>

/**
 * @brief Categorizes monitoring events detected during workload execution.
 * 
 * Modeled after HTCondor Job Event types (ULogEventNumber) and
 * Slurm state change notifications:
 * - STARTED: Job process spawned and running.
 * - COMPLETED: Process exited normally with exit code 0.
 * - FAILED: Process terminated with an application error or crash.
 * - HELD: Job placed in HELD quarantine state for inspection/diagnosis.
 * - TIMEOUT: Job terminated due to wall-clock limit expiration.
 */
enum class MonitoringEventType {
    STARTED,
    COMPLETED,
    FAILED,
    HELD,
    TIMEOUT,
    FENCED
};

inline std::string to_string(MonitoringEventType type) {
    switch (type) {
        case MonitoringEventType::STARTED:   return "STARTED";
        case MonitoringEventType::COMPLETED: return "COMPLETED";
        case MonitoringEventType::FAILED:    return "FAILED";
        case MonitoringEventType::HELD:      return "HELD";
        case MonitoringEventType::TIMEOUT:   return "TIMEOUT";
        case MonitoringEventType::FENCED:    return "FENCED";
    }
    return "UNKNOWN";
}

/**
 * @brief Telemetry record produced when a job event or state transition occurs.
 */
struct MonitoringEvent {
    int job_id;
    int node_id;
    std::string node_name;
    MonitoringEventType type;
    int exit_code;
    int64_t elapsed_ms;
    FailureInfo failure;
    std::string message;
    uint64_t epoch = 0;

    std::string to_string_summary() const {
        std::ostringstream oss;
        oss << "[Event: " << to_string(type) << "] "
            << "Job ID: " << job_id
            << " on Node " << node_id << " (" << node_name << ") | "
            << "Exit Code: " << exit_code << " | "
            << "Runtime: " << elapsed_ms << "ms | ";
        if (failure.has_failed()) {
            oss << "Failure: " << to_string(failure.type) << " (" << failure.reason << ")";
        } else {
            oss << message;
        }
        return oss.str();
    }
};
