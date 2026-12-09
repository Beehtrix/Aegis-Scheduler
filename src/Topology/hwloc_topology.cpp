#include "hwloc_topology.h"
#include <hwloc.h>
#include <unistd.h>
#include <sstream>
#include <algorithm>

HardwareTopology HwlocTopology::discover() {
    HardwareTopology info;

    char host_buf[256] = {0};
    if (gethostname(host_buf, sizeof(host_buf) - 1) == 0) {
        info.hostname = host_buf;
    } else {
        info.hostname = "localhost";
    }

    hwloc_topology_t topology = nullptr;
    if (hwloc_topology_init(&topology) != 0) {
        return info;
    }

    if (hwloc_topology_load(topology) != 0) {
        hwloc_topology_destroy(topology);
        return info;
    }

    // Machine-level attributes
    hwloc_obj_t machine = hwloc_get_root_obj(topology);
    if (machine) {
        const char* arch = hwloc_obj_get_info_by_name(machine, "Architecture");
        info.architecture = arch ? arch : "unknown";
        info.total_memory_mb = static_cast<int64_t>(machine->total_memory / (1024ULL * 1024ULL));
    }

    auto count_type = [topology](hwloc_obj_type_t type) -> unsigned {
        int n = hwloc_get_nbobjs_by_type(topology, type);
        return n > 0 ? static_cast<unsigned>(n) : 0;
    };

    info.packages = count_type(HWLOC_OBJ_PACKAGE);
    info.numa_nodes = count_type(HWLOC_OBJ_NUMANODE);
    info.physical_cores = count_type(HWLOC_OBJ_CORE);
    info.logical_pus = count_type(HWLOC_OBJ_PU);

    // Fallback if container/VM hides physical core objects
    if (info.physical_cores == 0 && info.logical_pus > 0) {
        info.physical_cores = info.logical_pus;
    }

    // Collect cache hierarchy (L1d, L2, L3)
    const hwloc_obj_type_t cache_types[] = {
        HWLOC_OBJ_L1CACHE,
        HWLOC_OBJ_L2CACHE,
        HWLOC_OBJ_L3CACHE
    };
    for (unsigned idx = 0; idx < 3; ++idx) {
        unsigned cnt = count_type(cache_types[idx]);
        if (cnt > 0) {
            hwloc_obj_t obj = hwloc_get_obj_by_type(topology, cache_types[idx], 0);
            int64_t kb = (obj && obj->attr) ? static_cast<int64_t>(obj->attr->cache.size / 1024ULL) : 0;
            info.caches.push_back(CacheLevelInfo{idx + 1, kb, cnt});
        }
    }

    // Collect NUMA node details
    for (unsigned i = 0; i < info.numa_nodes; ++i) {
        hwloc_obj_t numa = hwloc_get_obj_by_type(topology, HWLOC_OBJ_NUMANODE, i);
        if (numa) {
            int64_t mem_mb = static_cast<int64_t>(numa->total_memory / (1024ULL * 1024ULL));
            unsigned cores = 0;
            if (info.physical_cores > 0 && info.numa_nodes > 0) {
                cores = std::max(1u, info.physical_cores / info.numa_nodes);
            }
            info.numa_details.push_back(NumaNodeInfo{numa->os_index, mem_mb, cores});
        }
    }

    // Derive hardware feature tags for matchmaking
    if (!info.architecture.empty() && info.architecture != "unknown") {
        info.detected_features.push_back(info.architecture);
    }
    if (info.logical_pus > info.physical_cores) {
        info.detected_features.push_back("smt");
    }
    if (info.numa_nodes > 1) {
        info.detected_features.push_back("multi-numa");
    }
    for (const auto& c : info.caches) {
        if (c.level == 3) {
            info.detected_features.push_back("l3-cache");
        }
    }
    info.detected_features.push_back("hwloc");

    hwloc_topology_destroy(topology);
    return info;
}

std::string HardwareTopology::to_string_tree() const {
    std::ostringstream oss;
    oss << "Machine: " << hostname << " (" << architecture << ")\n"
        << "  Packages (Sockets) : " << packages << "\n"
        << "  NUMA Nodes         : " << numa_nodes << "\n"
        << "  Physical Cores     : " << physical_cores << "\n"
        << "  Logical PUs        : " << logical_pus << "\n"
        << "  Total Memory       : " << total_memory_mb << " MB\n";

    if (!caches.empty()) {
        oss << "  Cache Hierarchy    :\n";
        for (const auto& c : caches) {
            oss << "    L" << c.level << "d x" << c.count << " (" << c.size_kb << " KB each)\n";
        }
    }

    if (!numa_details.empty()) {
        oss << "  NUMA Domains       :\n";
        for (const auto& n : numa_details) {
            oss << "    NUMA #" << n.os_index << ": " << n.memory_mb << " MB, ~"
                << n.core_count << " cores\n";
        }
    }

    if (!detected_features.empty()) {
        oss << "  Detected Features  : ";
        for (size_t i = 0; i < detected_features.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << detected_features[i];
        }
        oss << "\n";
    }
    return oss.str();
}

std::shared_ptr<Node> HwlocTopology::create_host_node(int node_id,
                                                      const std::string& partition,
                                                      int gpus) {
    HardwareTopology topo = discover();
    int cpus = topo.physical_cores > 0 ? static_cast<int>(topo.physical_cores) : 4;
    int mem_mb = topo.total_memory_mb > 0 ? static_cast<int>(topo.total_memory_mb) : 4096;
    std::string name = topo.hostname.empty() ? "local-host" : topo.hostname;

    return std::make_shared<Node>(
        node_id,
        name,
        cpus,
        mem_mb,
        gpus,
        partition,
        topo.detected_features
    );
}
