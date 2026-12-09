cmake_minimum_required(VERSION 3.20)
project(Aegis_Scheduler)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(HPX QUIET)
find_package(PkgConfig REQUIRED)
pkg_check_modules(HWLOC REQUIRED hwloc)
pkg_check_modules(NCURSES REQUIRED ncursesw)

add_library(aegis_core STATIC
        src/Job/job_state.h
        src/Job/job_state.cpp
        src/Job/job.h
        src/Job/job.cpp
        src/Resource/resource.h
        src/Resource/resource.cpp
        src/Node/node_state.h
        src/Node/node_state.cpp
        src/Node/node.h
        src/Node/node.cpp
        src/Queue/job_queue.h
        src/Queue/job_queue.cpp
        src/Scheduler/scheduler.h
        src/Scheduler/scheduler.cpp
        src/Execution/executor.h
        src/Execution/executor.cpp
        src/Monitoring/monitoring_event.h
        src/Monitoring/job_monitor.h
        src/Monitoring/job_monitor.cpp
        src/Failure/failure_info.h
        src/Failure/failure_detector.h
        src/Failure/failure_detector.cpp
        src/Recovery/recovery_action.h
        src/Recovery/recovery_manager.h
        src/Recovery/recovery_manager.cpp
        src/Profiler/workload_profiler.h
        src/Profiler/workload_profiler.cpp
        src/Topology/hwloc_topology.h
        src/Topology/hwloc_topology.cpp
        src/Persistence/state_store.h
        src/Persistence/state_store.cpp
        src/Cluster/cluster_engine.h
        src/Cluster/cluster_engine.cpp)

target_include_directories(aegis_core PUBLIC
        src/Job
        src/Resource
        src/Node
        src/Queue
        src/Scheduler
        src/Execution
        src/Monitoring
        src/Failure
        src/Recovery
        src/Profiler
        src/Topology
        src/Persistence
        src/Cluster
        ${HWLOC_INCLUDE_DIRS})

target_link_libraries(aegis_core PUBLIC ${HWLOC_LIBRARIES})

add_library(aegis_ui STATIC
        src/CLI/aegis_cli.h
        src/CLI/aegis_cli.cpp
        src/TUI/aegis_tui.h
        src/TUI/aegis_tui.cpp)

target_include_directories(aegis_ui PUBLIC
        src/CLI
        src/TUI
        ${NCURSES_INCLUDE_DIRS})

target_link_libraries(aegis_ui PUBLIC aegis_core ${NCURSES_LIBRARIES})

if(HPX_FOUND)
    message(STATUS "HPX found: building Aegis_Scheduler runtime binary")
    add_executable(Aegis_Scheduler main.cpp)
    target_link_libraries(Aegis_Scheduler PRIVATE aegis_ui HPX::hpx HPX::wrap_main)
else()
    message(STATUS "HPX not found: skipping Aegis_Scheduler binary; building aegis_core and CTest suite")
endif()

enable_testing()

set(AEGIS_TEST_TARGETS
        test_job
        test_resource_node
        test_queue_scheduler
        test_failure_recovery
        test_execution_monitor
        test_profiler_backfill
        test_hwloc_topology
        test_persistence
        test_fault_injection)

foreach(TEST_NAME ${AEGIS_TEST_TARGETS})
    add_executable(${TEST_NAME} tests/${TEST_NAME}.cpp)
    target_link_libraries(${TEST_NAME} PRIVATE aegis_core)
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endforeach()

find_package(Doxygen QUIET)
if(DOXYGEN_FOUND)
    add_custom_target(docs
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/build/docs
        COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMMENT "Generating Doxygen API documentation into build/docs/html"
        VERBATIM)
endif()
