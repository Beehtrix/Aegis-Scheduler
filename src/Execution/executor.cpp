#include "executor.h"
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
        job->record_failure(-1);
        node->release(*job);
        return LaunchResult{false, -1, "Failed to fork child process: " + std::string(strerror(errno))};
    }

    if (pid == 0) {
        // Child process: execute the workload
        execvp(argv[0], const_cast<char* const*>(argv.data()));
        _exit(127);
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
        job->record_failure(-1);
        if (node) {
            node->release(*job);
        }
        return ExecutionResult{false, -1, "Failed waiting for child process"};
    }

    int exit_code = -1;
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
            job->record_failure(exit_code);
            msg << "Process failed with non-zero exit code: " << exit_code;
        }
    } else if (WIFSIGNALED(status)) {
        int sig = WTERMSIG(status);
        success = false;
        exit_code = 128 + sig;
        job->record_failure(exit_code);
        msg << "Process terminated by signal: " << sig;
    } else {
        success = false;
        job->record_failure(-1);
        msg << "Process terminated abnormally";
    }

    if (node) {
        node->release(*job);
    }

    return ExecutionResult{success, exit_code, msg.str()};
}
