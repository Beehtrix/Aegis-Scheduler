#pragma once

#include <string>
#include <sstream>

/**
 * @brief Categorizes monitoring events detected during workload execution.
 * 
 * Modeled after HTCondor Job Event types (ULogEventNumber) and
 * Slurm state change notifications:
 * - STARTED: Job process spawned and running.
 * - COMPLETED: Process exited normally with exit code 0.
 * - FAILED: Process terminated with non-zero exit code.
 * - SIGNALED: Process terminated by OS signal.
 */
enum class MonitoringEventType {
    STARTED,
    COMPLETED,
    FAILED,
    SIGNALED
};

inline std::string to_string(MonitoringEventType type) {
    switch (type) {
        case MonitoringEventType::STARTED:   return "STARTED";
        case MonitoringEventType::COMPLETED: return "COMPLETED";
        case MonitoringEventType::FAILED:    return "FAILED";
        case MonitoringEventType::SIGNALED:  return "SIGNALED";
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
    std::string message;

    std::string to_string_summary() const {
        std::ostringstream oss;
        oss << "[Event: " << to_string(type) << "] "
            << "Job ID: " << job_id
            << " on Node " << node_id << " (" << node_name << ") | "
            << "Exit Code: " << exit_code << " | "
            << "Runtime: " << elapsed_ms << "ms | "
            << message;
        return oss.str();
    }
};
