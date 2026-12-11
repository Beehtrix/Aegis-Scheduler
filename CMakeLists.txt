cmake_minimum_required(VERSION 3.20)
project(Aegis_Scheduler VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(HPX QUIET)
find_package(PkgConfig QUIET)

if(PKG_CONFIG_FOUND)
    pkg_check_modules(HWLOC QUIET hwloc)
    pkg_check_modules(NCURSES QUIET ncursesw)
endif()

if(NOT HWLOC_FOUND)
    find_path(HWLOC_INCLUDE_DIRS hwloc.h)
    find_library(HWLOC_LIBRARIES hwloc)
    if(NOT HWLOC_INCLUDE_DIRS OR NOT HWLOC_LIBRARIES)
        message(FATAL_ERROR
            "hwloc development library not found.\n"
            "Install it using one of:\n"
            "  Ubuntu/Debian : sudo apt install pkg-config libhwloc-dev\n"
            "  macOS (brew)  : brew install pkg-config hwloc\n"
            "  vcpkg         : vcpkg install hwloc")
    endif()
endif()

if(NOT NCURSES_FOUND)
    find_path(NCURSES_INCLUDE_DIRS NAMES ncursesw/ncurses.h ncurses.h)
    find_library(NCURSES_LIBRARIES NAMES ncursesw ncurses)
    if(NOT NCURSES_INCLUDE_DIRS OR NOT NCURSES_LIBRARIES)
        message(FATAL_ERROR
            "ncursesw development library not found.\n"
            "Install it using one of:\n"
            "  Ubuntu/Debian : sudo apt install pkg-config libncurses-dev\n"
            "  macOS (brew)  : brew install pkg-config ncurses\n"
            "  vcpkg         : vcpkg install ncurses")
    endif()
endif()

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
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Job>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Resource>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Node>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Queue>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Scheduler>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Execution>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Monitoring>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Failure>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Recovery>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Profiler>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Topology>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Persistence>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/Cluster>
        ${HWLOC_INCLUDE_DIRS})

target_link_libraries(aegis_core PUBLIC ${HWLOC_LIBRARIES})

add_library(aegis_ui STATIC
        src/CLI/aegis_cli.h
        src/CLI/aegis_cli.cpp
        src/TUI/aegis_tui.h
        src/TUI/aegis_tui.cpp)

target_include_directories(aegis_ui PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/CLI>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/TUI>
        ${NCURSES_INCLUDE_DIRS})

target_link_libraries(aegis_ui PUBLIC aegis_core ${NCURSES_LIBRARIES})

if(HPX_FOUND)
    message(STATUS "HPX found: building Aegis_Scheduler runtime binary")
    add_executable(Aegis_Scheduler main.cpp)
    target_link_libraries(Aegis_Scheduler PRIVATE aegis_ui HPX::hpx HPX::wrap_main)
    install(TARGETS Aegis_Scheduler RUNTIME DESTINATION bin)
else()
    message(STATUS "HPX not found: skipping Aegis_Scheduler binary; building aegis_core and CTest suite")
endif()

include(GNUInstallDirs)
install(TARGETS aegis_core aegis_ui
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY src/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/aegis
        FILES_MATCHING PATTERN "*.h")
install(FILES README.md LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR})

set(CPACK_PACKAGE_NAME "aegis-scheduler")
set(CPACK_PACKAGE_VENDOR "Aegis Scheduler")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "C++20 HPC Job Scheduler & Self-Healing Orchestration Engine")
set(CPACK_GENERATOR "TGZ")
include(CPack)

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
        test_fault_injection
        test_cli)

foreach(TEST_NAME ${AEGIS_TEST_TARGETS})
    add_executable(${TEST_NAME} tests/${TEST_NAME}.cpp)
    target_link_libraries(${TEST_NAME} PRIVATE aegis_core)
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endforeach()

# The CLI lives in aegis_ui (it needs ncurses), so its test links that target too.
target_link_libraries(test_cli PRIVATE aegis_ui)

find_package(Doxygen QUIET)
if(DOXYGEN_FOUND)
    add_custom_target(docs
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/build/docs
        COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMMENT "Generating Doxygen API documentation into build/docs/html"
        VERBATIM)
endif()
