#include "hwloc_topology.h"
#include "cluster_engine.h"
#include <cassert>
#include <iostream>

int main() {
    // 1. Real hwloc hardware discovery
    HardwareTopology topo = HwlocTopology::discover();
    assert(!topo.hostname.empty());
    assert(topo.physical_cores >= 1);
    assert(topo.logical_pus >= topo.physical_cores);
    assert(topo.total_memory_mb > 0);
    assert(!topo.to_string_tree().empty());

    // 2. Host node creation from hwloc capacity
    auto host_node = HwlocTopology::create_host_node(1, "local", 0);
    assert(host_node != nullptr);
    assert(host_node->get_resource().get_total_cpus() == static_cast<int>(topo.physical_cores));
    assert(host_node->get_resource().get_total_memory() == static_cast<int>(topo.total_memory_mb));
    assert(host_node->has_feature("hwloc"));

    // 3. ClusterEngine smoke test
    ClusterEngine engine(SchedulingPolicy::BEST_FIT);
    engine.init_default_cluster(true);
    assert(engine.get_nodes().size() == 2);

    int jid = engine.submit_job("test", "/bin/true", {}, 1, 256, 0, 10, 1000, 0);
    assert(jid == 1);
    assert(engine.pending_count() == 1);
    assert(engine.hold_job(jid));
    assert(engine.held_count() == 1);
    assert(engine.release_job(jid));
    assert(engine.pending_count() == 1);
    assert(engine.cancel_job(jid));
    assert(engine.pending_count() == 0);

    std::cout << "test_hwloc_topology passed\n";
    return 0;
}
