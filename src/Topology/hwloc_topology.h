#pragma once

#include "node.h"
#include <string>
#include <vector>
#include <memory>
#include <cstdint>

/**
 * @brief Represents a hardware cache level discovered via hwloc.
 */
struct CacheLevelInfo {
    unsigned level;
    int64_t size_kb;
    unsigned count;
};

/**
 * @brief Represents a NUMA node discovered via hwloc.
 */
struct NumaNodeInfo {
    unsigned os_index;
    int64_t memory_mb;
    unsigned core_count;
};

/**
 * @brief Hardware topology snapshot of the host machine discovered via libhwloc.
 */
struct HardwareTopology {
    std::string hostname;
    std::string architecture;
    unsigned packages = 0;
    unsigned numa_nodes = 0;
    unsigned physical_cores = 0;
    unsigned logical_pus = 0;
    int64_t total_memory_mb = 0;
    std::vector<CacheLevelInfo> caches;
    std::vector<NumaNodeInfo> numa_details;
    std::vector<std::string> detected_features;

    std::string to_string_tree() const;
};

/**
 * @brief Discovers real host hardware topology using libhwloc and
 * constructs topology-aware compute Node representations.
 */
class HwlocTopology {
public:
    static HardwareTopology discover();

    /**
     * @brief Creates a Node sized to the discovered host CPU and memory capacity,
     * tagged with detected hardware features (e.g. numa, smt, l3-cache).
     */
    static std::shared_ptr<Node> create_host_node(int node_id,
                                                  const std::string& partition = "local",
                                                  int gpus = 0);
};
