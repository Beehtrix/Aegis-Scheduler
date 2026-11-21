#include "executor.h"
#include "failure_detector.h"
#include <unistd.h>
#include <sys/wait.h>
#include <vector>
#include <sstream>
#include <cstring>

LaunchResult Executor::launch(const Allocation& allocation) {
    return launch(allocation.job, allocation.node);
}

LaunchResult Executor::launch(std::shared_ptr<Job> job, std::shared_ptr<Node> node) {
    if (!job) {
        return LaunchResult{false, -1, "Invalid job pointer"};
    }
    if (!node) {
        return LaunchResult{false, -1, "Invalid node pointer"};
    }

    // Prepare argument array for execvp
    std::vector<const char*> argv;
    argv.push_back(job->get_executable().c_str());
    for (const auto& arg : job->get_arguments()) {
        argv.push_back(arg.c_str());
    }
    argv.push_back(nullptr);

    pid_t pid = fork();

    if (pid < 0) {
        FailureInfo failure(
            FailureType::SYSTEM_ERROR,
            -1,
            -1,
            "Failed to fork child process: " + std::string(strerror(errno))
        );
        job->record_failure(failure);
        node->release(*job);
        return LaunchResult{false, -1, failure.reason};
    }

    if (pid == 0) {
        // Child process: execute the workload
        execvp(argv[0], const_cast<char* const*>(argv.data()));
        // Distinguish ENOENT (not found) vs EACCES (permission denied)
        if (errno == ENOENT) {
            _exit(127);
        } else if (errno == EACCES) {
            _exit(126);
        } else {
            _exit(127);
        }
    }

    // Parent process: record launch accounting without blocking
    job->record_launch(pid, node->get_id());

    std::ostringstream msg;
    msg << "Process successfully spawned with PID " << pid;
    return LaunchResult{true, pid, msg.str()};
}

ExecutionResult Executor::execute(const Allocation& allocation) {
    return execute(allocation.job, allocation.node);
}

ExecutionResult Executor::execute(std::shared_ptr<Job> job, std::shared_ptr<Node> node) {
    LaunchResult launch_res = launch(job, node);
    if (!launch_res.success) {
        return ExecutionResult{false, -1, launch_res.message};
    }

    int status = 0;
    if (waitpid(launch_res.pid, &status, 0) < 0) {
        FailureInfo failure(FailureType::SYSTEM_ERROR, -1, -1, "Failed waiting for child process");
        job->record_failure(failure);
        if (node) {
            node->release(*job);
        }
        return ExecutionResult{false, -1, failure.reason};
    }

    int exit_code = -1;
    int sig = -1;
    bool success = false;
    std::ostringstream msg;

    if (WIFEXITED(status)) {
        exit_code = WEXITSTATUS(status);
        if (exit_code == 0) {
            success = true;
            job->record_completion(exit_code);
            msg << "Process exited successfully (exit code 0)";
        } else {
            success = false;
            FailureInfo failure = FailureDetector::classify_process_exit(exit_code, -1);
            if (FailureDetector::should_hold(failure.type)) {
                job->record_hold(failure);
            } else {
                job->record_failure(failure);
            }
            msg << failure.reason;
        }
    } else if (WIFSIGNALED(status)) {
        sig = WTERMSIG(status);
        success = false;
        exit_code = 128 + sig;
        FailureInfo failure = FailureDetector::classify_process_exit(exit_code, sig);
        job->record_failure(failure);
        msg << failure.reason;
    } else {
        success = false;
        FailureInfo failure(FailureType::SYSTEM_ERROR, -1, -1, "Process terminated abnormally");
        job->record_failure(failure);
        msg << failure.reason;
    }

    if (node) {
        node->release(*job);
    }

    return ExecutionResult{success, exit_code, msg.str()};
}
