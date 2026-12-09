#include "node.h"
#include <utility>
#include <sstream>

Node::Node(int id,
           std::string name,
           int total_cpus,
           int total_memory,
           int total_gpus,
           std::string partition,
           std::vector<std::string> features)
    : id_(id),
      name_(std::move(name)),
      state_(NodeState::READY),
      resource_(total_cpus, total_memory, total_gpus),
      partition_(partition.empty() ? "default" : std::move(partition)),
      features_(features.begin(), features.end()) {}

int Node::get_id() const {
    return id_;
}

const std::string& Node::get_name() const {
    return name_;
}

NodeState Node::get_state() const {
    return state_;
}

void Node::set_state(NodeState new_state) {
    state_ = new_state;
}

const std::string& Node::get_partition() const {
    return partition_;
}

void Node::set_partition(std::string partition) {
    partition_ = partition.empty() ? "default" : std::move(partition);
}

void Node::add_feature(const std::string& feature) {
    if (!feature.empty()) {
        features_.insert(feature);
    }
}

bool Node::has_feature(const std::string& feature) const {
    return features_.find(feature) != features_.end();
}

bool Node::has_all_features(const std::vector<std::string>& required) const {
    for (const auto& req : required) {
        if (!has_feature(req)) {
            return false;
        }
    }
    return true;
}

const std::unordered_set<std::string>& Node::get_features() const {
    return features_;
}

const Resource& Node::get_resource() const {
    return resource_;
}

Resource& Node::get_resource() {
    return resource_;
}

bool Node::can_fit(const Job& job) const {
    if (state_ != NodeState::READY) {
        return false;
    }
    if (!job.get_required_partition().empty() &&
        job.get_required_partition() != partition_) {
        return false;
    }
    if (!has_all_features(job.get_required_features())) {
        return false;
    }
    return resource_.can_allocate(
        job.get_requested_cpus(),
        job.get_requested_memory(),
        job.get_requested_gpus()
    );
}

bool Node::can_fit(int cpus, int memory, int gpus) const {
    if (state_ != NodeState::READY) {
        return false;
    }
    return resource_.can_allocate(cpus, memory, gpus);
}

bool Node::allocate(const Job& job) {
    if (!can_fit(job)) {
        return false;
    }
    return resource_.allocate(
        job.get_requested_cpus(),
        job.get_requested_memory(),
        job.get_requested_gpus()
    );
}

bool Node::allocate(int cpus, int memory, int gpus) {
    if (state_ != NodeState::READY) {
        return false;
    }
    return resource_.allocate(cpus, memory, gpus);
}

bool Node::release(const Job& job) {
    return release(
        job.get_requested_cpus(),
        job.get_requested_memory(),
        job.get_requested_gpus()
    );
}

bool Node::release(int cpus, int memory, int gpus) {
    return resource_.release(cpus, memory, gpus);
}

std::string Node::to_string_summary() const {
    std::ostringstream oss;
    oss << "[Node " << id_ << ": " << name_ << "] "
        << "Partition: " << partition_ << " | "
        << "State: " << to_string(state_) << " | "
        << resource_.to_string();
    return oss.str();
}
