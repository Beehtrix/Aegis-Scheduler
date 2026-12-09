#include "hwloc_topology.h"
#include "cluster_engine.h"
#include "test_common.h"
#include <iostream>

int main() {
    // 1. Real hwloc hardware discovery
    HardwareTopology topo = HwlocTopology::discover();
    AEGIS_CHECK(!topo.hostname.empty());
    AEGIS_CHECK(topo.physical_cores >= 1);
    AEGIS_CHECK(topo.logical_pus >= topo.physical_cores);
    AEGIS_CHECK(topo.total_memory_mb > 0);
    AEGIS_CHECK(!topo.to_string_tree().empty());

    // 2. Host node creation from hwloc capacity
    auto host_node = HwlocTopology::create_host_node(1, "local", 0);
    AEGIS_CHECK(host_node != nullptr);
    AEGIS_CHECK(host_node->get_resource().get_total_cpus() == static_cast<int>(topo.physical_cores));
    AEGIS_CHECK(host_node->get_resource().get_total_memory() == static_cast<int>(topo.total_memory_mb));
    AEGIS_CHECK(host_node->has_feature("hwloc"));

    // 3. ClusterEngine smoke test
    ClusterEngine engine(SchedulingPolicy::BEST_FIT);
    engine.init_default_cluster(true);
    AEGIS_CHECK(engine.get_nodes().size() == 2);

    int jid = engine.submit_job("test", "/bin/true", {}, 1, 256, 0, 10, 1000, 0);
    AEGIS_CHECK(jid == 1);
    AEGIS_CHECK(engine.pending_count() == 1);
    AEGIS_CHECK(engine.hold_job(jid));
    AEGIS_CHECK(engine.held_count() == 1);
    AEGIS_CHECK(engine.release_job(jid));
    AEGIS_CHECK(engine.pending_count() == 1);
    AEGIS_CHECK(engine.cancel_job(jid));
    AEGIS_CHECK(engine.pending_count() == 0);

    std::cout << "test_hwloc_topology passed\n";
    return 0;
}
