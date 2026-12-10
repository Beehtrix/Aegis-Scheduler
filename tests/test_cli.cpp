#include "aegis_cli.h"
#include "cluster_engine.h"
#include "test_common.h"

#include <memory>
#include <string>
#include <vector>

/**
 * @brief Covers AegisCLI::run_oneshot_exec(): flag parsing, flag aliases,
 * error paths, and the submit-and-wait loop against a live node.
 */

namespace {

std::vector<std::string> args(std::initializer_list<const char*> items) {
    std::vector<std::string> out;
    for (const char* item : items) out.emplace_back(item);
    return out;
}

std::unique_ptr<ClusterEngine> engine_with_node() {
    auto engine = std::make_unique<ClusterEngine>();
    engine->add_node(std::make_shared<Node>(
        1, "cli-node", 4, 8192, 0, "batch", std::vector<std::string>{"ssd", "fast"}));
    return engine;
}

} // namespace

int main() {
    // Every documented flag is accepted and the job runs to completion.
    {
        auto engine = engine_with_node();
        const int rc = AegisCLI::run_oneshot_exec(*engine, args({
            "--cpus", "2", "--mem", "1024", "--gpus", "0", "--pri", "5",
            "--limit", "60000", "--retries", "1", "--part", "batch",
            "--feat", "ssd", "--", "/bin/true"}));
        AEGIS_CHECK(rc == 0);
        AEGIS_CHECK(engine->get_all_jobs().size() == 1);
    }

    // The short aliases parse the same way.
    {
        auto engine = engine_with_node();
        const int rc = AegisCLI::run_oneshot_exec(*engine, args({
            "--cpu", "1", "--memory", "256", "--priority", "3",
            "--time-limit", "60000", "--partition", "batch",
            "--feature", "ssd", "--", "/bin/true"}));
        AEGIS_CHECK(rc == 0);
    }

    // A non-zero exit of the child process is passed back as the return code.
    {
        auto engine = engine_with_node();
        const int rc = AegisCLI::run_oneshot_exec(*engine, args({
            "--", "/bin/sh", "-c", "exit 3"}));
        AEGIS_CHECK(rc == 3);
    }

    // No executable: usage error.
    {
        auto engine = engine_with_node();
        AEGIS_CHECK(AegisCLI::run_oneshot_exec(*engine, args({"--cpus", "1"})) == 1);
        AEGIS_CHECK(engine->get_all_jobs().empty());
    }

    // An empty token list is a usage error, not a crash.
    {
        auto engine = engine_with_node();
        AEGIS_CHECK(AegisCLI::run_oneshot_exec(*engine, {}) == 1);
    }

    // Unknown flag: rejected before anything is submitted.
    {
        auto engine = engine_with_node();
        AEGIS_CHECK(AegisCLI::run_oneshot_exec(*engine, args({
            "--bogus", "1", "--", "/bin/true"})) == 1);
        AEGIS_CHECK(engine->get_all_jobs().empty());
    }

    // Non-numeric value for a numeric flag: rejected, no job submitted.
    {
        auto engine = engine_with_node();
        AEGIS_CHECK(AegisCLI::run_oneshot_exec(*engine, args({
            "--cpus", "two", "--", "/bin/true"})) == 1);
        AEGIS_CHECK(engine->get_all_jobs().empty());
    }

    // A flag without its value at the end of the line: rejected.
    {
        auto engine = engine_with_node();
        AEGIS_CHECK(AegisCLI::run_oneshot_exec(*engine, args({"--mem"})) == 1);
        AEGIS_CHECK(engine->get_all_jobs().empty());
    }

    // A job that fits no node aborts the wait with 2 instead of spinning.
    {
        auto engine = std::make_unique<ClusterEngine>();
        const int rc = AegisCLI::run_oneshot_exec(*engine, args({"--", "/bin/true"}));
        AEGIS_CHECK(rc == 2);
    }

    return 0;
}
