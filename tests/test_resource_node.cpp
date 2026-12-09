#include "resource.h"
#include "node.h"
#include "job.h"
#include "test_common.h"
#include <iostream>

int main() {
    // 1. Resource allocation & over-allocation guards (CPU, Memory, GPU)
    Resource res(8, 16384, 2);
    AEGIS_CHECK(res.can_allocate(4, 8192, 1));
    AEGIS_CHECK(res.allocate(4, 8192, 1));
    AEGIS_CHECK(res.get_available_cpus() == 4);
    AEGIS_CHECK(res.get_available_memory() == 8192);
    AEGIS_CHECK(res.get_available_gpus() == 1);

    // Reject over-allocation
    AEGIS_CHECK(!res.can_allocate(5, 1024, 0));
    AEGIS_CHECK(!res.allocate(5, 1024, 0));
    AEGIS_CHECK(!res.can_allocate(1, 1024, 2)); // GPU over-allocation
    AEGIS_CHECK(!res.allocate(-1, 1024, 0));    // Negative guard

    // Reject over-release
    AEGIS_CHECK(!res.release(5, 0, 0));
    AEGIS_CHECK(!res.release(0, 0, 2));
    AEGIS_CHECK(res.release(4, 8192, 1));
    AEGIS_CHECK(res.get_available_cpus() == 8);
    AEGIS_CHECK(res.get_available_gpus() == 2);

    // 2. Node state, partition, and feature matching
    Node gpu_node(1, "gpu-01", 16, 65536, 4, "gpu", {"avx512", "nvlink"});
    AEGIS_CHECK(gpu_node.get_state() == NodeState::READY);
    AEGIS_CHECK(gpu_node.has_feature("avx512"));
    AEGIS_CHECK(!gpu_node.has_feature("infiniband"));

    Job gpu_job(10, "alice", "/bin/true", {}, 4, 8192, 10, 0, 0, 2, "gpu", {"avx512"});
    AEGIS_CHECK(gpu_node.can_fit(gpu_job));
    AEGIS_CHECK(gpu_node.allocate(gpu_job));
    AEGIS_CHECK(gpu_node.get_resource().get_available_gpus() == 2);
    AEGIS_CHECK(gpu_node.release(gpu_job));
    AEGIS_CHECK(gpu_node.get_resource().get_available_gpus() == 4);

    // Partition mismatch
    Job wrong_part(11, "bob", "/bin/true", {}, 1, 512, 10, 0, 0, 0, "cpu-only", {});
    AEGIS_CHECK(!gpu_node.can_fit(wrong_part));

    // Feature mismatch
    Job missing_feat(12, "carol", "/bin/true", {}, 1, 512, 10, 0, 0, 0, "gpu", {"infiniband"});
    AEGIS_CHECK(!gpu_node.can_fit(missing_feat));

    // DRAINING & DOWN nodes reject new allocations
    gpu_node.set_state(NodeState::DRAINING);
    AEGIS_CHECK(!gpu_node.can_fit(gpu_job));
    gpu_node.set_state(NodeState::DOWN);
    AEGIS_CHECK(!gpu_node.can_fit(gpu_job));

    std::cout << "test_resource_node passed\n";
    return 0;
}
