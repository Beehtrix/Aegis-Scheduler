#include "job.h"
#include <utility>

Job::Job(int id,
         std::string owner,
         std::string executable,
         std::vector<std::string> arguments,
         int requested_cpus,
         int requested_memory,
         int priority,
         int64_t time_limit_ms,
         int max_retries,
         int requested_gpus,
         std::string required_partition,
         std::vector<std::string> required_features)
    : id_(id),
      owner_(std::move(owner)),
      executable_(std::move(executable)),
      arguments_(std::move(arguments)),
      requested_cpus_(requested_cpus),
      requested_memory_(requested_memory),
      requested_gpus_(requested_gpus > 0 ? requested_gpus : 0),
      priority_(priority),
      required_partition_(std::move(required_partition)),
      required_features_(std::move(required_features)),
      state_(JobState::IDLE),
      pid_(-1),
      assigned_node_id_(-1),
      dispatch_epoch_(0),
      start_time_(),
      end_time_(),
      exit_code_(-1),
      time_limit_ms_(time_limit_ms),
      retry_count_(0),
      max_retries_(max_retries > 0 ? max_retries : 0),
      failure_info_() {}

int Job::get_id() const {
    return id_;
}

const std::string& Job::get_owner() const {
    return owner_;
}

const std::string& Job::get_executable() const {
    return executable_;
}

const std::vector<std::string>& Job::get_arguments() const {
    return arguments_;
}

int Job::get_requested_cpus() const {
    return requested_cpus_;
}

int Job::get_requested_memory() const {
    return requested_memory_;
}

int Job::get_requested_gpus() const {
    return requested_gpus_;
}

int Job::get_priority() const {
    return priority_;
}

void Job::boost_priority(int delta) {
    if (delta > 0) {
        priority_ += delta;
    }
}

int64_t Job::get_time_limit_ms() const {
    return time_limit_ms_;
}

void Job::set_time_limit_ms(int64_t time_limit_ms) {
    time_limit_ms_ = time_limit_ms > 0 ? time_limit_ms : 0;
}

const std::string& Job::get_required_partition() const {
    return required_partition_;
}

void Job::set_required_partition(std::string partition) {
    required_partition_ = std::move(partition);
}

const std::vector<std::string>& Job::get_required_features() const {
    return required_features_;
}

void Job::add_required_feature(std::string feature) {
    if (!feature.empty()) {
        required_features_.push_back(std::move(feature));
    }
}

JobState Job::get_state() const {
    return state_;
}

pid_t Job::get_pid() const {
    return pid_;
}

int Job::get_assigned_node_id() const {
    return assigned_node_id_;
}

uint64_t Job::get_dispatch_epoch() const {
    return dispatch_epoch_;
}

bool Job::is_active_epoch(uint64_t epoch) const {
    return state_ == JobState::RUNNING && dispatch_epoch_ == epoch;
}

int Job::get_exit_code() const {
    return exit_code_;
}

int64_t Job::get_elapsed_time_ms() const {
    if (start_time_ == std::chrono::system_clock::time_point()) {
        return 0;
    }
    auto end = (end_time_ == std::chrono::system_clock::time_point()) 
               ? std::chrono::system_clock::now() 
               : end_time_;
    return std::chrono::duration_cast<std::chrono::milliseconds>(end - start_time_).count();
}

int Job::get_retry_count() const {
    return retry_count_;
}

int Job::get_max_retries() const {
    return max_retries_;
}

bool Job::can_retry() const {
    return retry_count_ < max_retries_;
}

const FailureInfo& Job::get_failure_info() const {
    return failure_info_;
}

void Job::record_launch(pid_t pid, int node_id) {
    ++dispatch_epoch_;
    pid_ = pid;
    assigned_node_id_ = node_id;
    start_time_ = std::chrono::system_clock::now();
    end_time_ = std::chrono::system_clock::time_point();
    mark_running();
}

void Job::record_completion(int exit_code) {
    exit_code_ = exit_code;
    end_time_ = std::chrono::system_clock::now();
    failure_info_ = FailureInfo(FailureType::NONE, exit_code, -1, "");
    mark_completed();
}

void Job::record_failure(const FailureInfo& failure) {
    failure_info_ = failure;
    exit_code_ = failure.exit_code;
    end_time_ = std::chrono::system_clock::now();
    mark_failed();
}

void Job::record_hold(const FailureInfo& failure) {
    failure_info_ = failure;
    exit_code_ = failure.exit_code;
    end_time_ = std::chrono::system_clock::now();
    hold();
}

bool Job::prepare_retry() {
    if (state_ != JobState::HELD || !can_retry()) {
        return false;
    }
    ++retry_count_;
    pid_ = -1;
    assigned_node_id_ = -1;
    start_time_ = std::chrono::system_clock::time_point();
    end_time_ = std::chrono::system_clock::time_point();
    exit_code_ = -1;
    failure_info_ = FailureInfo();
    return release();
}

bool Job::transition_to(JobState new_state) {
    if (!is_valid_transition(state_, new_state)) {
        return false;
    }
    state_ = new_state;
    return true;
}

bool Job::mark_running() {
    return transition_to(JobState::RUNNING);
}

bool Job::mark_completed() {
    return transition_to(JobState::COMPLETED);
}

bool Job::mark_failed() {
    return transition_to(JobState::FAILED);
}

bool Job::hold() {
    return transition_to(JobState::HELD);
}

bool Job::release() {
    return transition_to(JobState::IDLE);
}

bool Job::cancel() {
    return transition_to(JobState::CANCELED);
}
