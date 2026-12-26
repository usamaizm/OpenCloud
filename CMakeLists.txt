cmake_minimum_required(VERSION 3.16)

project(OpenCloud
    VERSION 0.1.0
    DESCRIPTION "A lightweight platform for heterogeneous cloud infrastructure"
    LANGUAGES C
)

include(CTest)
find_package(OpenSSL 1.1.1 REQUIRED COMPONENTS Crypto SSL)
find_package(Threads REQUIRED)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(opencloud_core STATIC
    src/core/version.c
    src/core/node.c
    src/core/config.c
    src/core/agent.c
    src/core/identity.c
    src/network/transport.c
    src/network/tcp.c
    src/network/protocol.c
    src/cluster/membership.c
    src/cluster/desired_state.c
    src/cluster/session.c
    src/cluster/service.c
    src/runtime/workload.c
    src/runtime/workload_manager.c
    src/platform/platform.c
)
if(WIN32)
    target_sources(opencloud_core PRIVATE src/runtime/process_windows.c src/runtime/workload_service_windows.c src/runtime/windows_service.c)
else()
    target_sources(opencloud_core PRIVATE src/runtime/process_posix.c src/runtime/workload_service_posix.c)
endif()
target_include_directories(opencloud_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(opencloud_core PUBLIC c_std_17)
target_link_libraries(opencloud_core PUBLIC OpenSSL::Crypto OpenSSL::SSL Threads::Threads)
if(WIN32)
    target_link_libraries(opencloud_core PUBLIC ws2_32 advapi32)
endif()

if(MSVC)
    target_compile_options(opencloud_core PRIVATE /W4)
else()
    target_compile_options(opencloud_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

add_executable(opencloud cli/main.c)
target_link_libraries(opencloud PRIVATE opencloud_core)

if(BUILD_TESTING)
    if(WIN32)
        add_executable(opencloud_workload_windows_tests tests/test_workload_windows.c)
        target_link_libraries(opencloud_workload_windows_tests PRIVATE opencloud_core)
        target_compile_options(opencloud_workload_windows_tests PRIVATE $<$<C_COMPILER_ID:MSVC>:/UNDEBUG> $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
        add_test(NAME opencloud_workload_windows_tests COMMAND opencloud_workload_windows_tests)

        add_executable(opencloud_workload_service_windows_tests tests/test_workload_service_windows.c)
        target_link_libraries(opencloud_workload_service_windows_tests PRIVATE opencloud_core)
        target_compile_options(opencloud_workload_service_windows_tests PRIVATE $<$<C_COMPILER_ID:MSVC>:/UNDEBUG> $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
        add_test(NAME opencloud_workload_service_windows_tests COMMAND opencloud_workload_service_windows_tests)
        set_tests_properties(opencloud_workload_service_windows_tests PROPERTIES TIMEOUT 30)

        add_executable(opencloud_windows_service_tests tests/test_windows_service.c)
        target_link_libraries(opencloud_windows_service_tests PRIVATE opencloud_core)
        target_compile_options(opencloud_windows_service_tests PRIVATE $<$<C_COMPILER_ID:MSVC>:/UNDEBUG> $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
        add_test(NAME opencloud_windows_service_tests COMMAND opencloud_windows_service_tests)
        set_tests_properties(opencloud_windows_service_tests PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
    endif()

    add_executable(opencloud_core_tests tests/test_core.c)
    target_link_libraries(opencloud_core_tests PRIVATE opencloud_core)
    target_compile_options(opencloud_core_tests PRIVATE $<$<C_COMPILER_ID:MSVC>:/UNDEBUG> $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
    add_test(NAME opencloud_core_tests COMMAND opencloud_core_tests)

    add_executable(opencloud_cluster_tests tests/test_cluster.c)
    target_link_libraries(opencloud_cluster_tests PRIVATE opencloud_core)
    target_compile_options(opencloud_cluster_tests PRIVATE $<$<C_COMPILER_ID:MSVC>:/UNDEBUG> $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
    add_test(NAME opencloud_cluster_tests COMMAND opencloud_cluster_tests)

    add_executable(opencloud_desired_state_tests tests/test_desired_state.c)
    target_link_libraries(opencloud_desired_state_tests PRIVATE opencloud_core)
    target_compile_options(opencloud_desired_state_tests PRIVATE $<$<C_COMPILER_ID:MSVC>:/UNDEBUG> $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
    add_test(NAME opencloud_desired_state_tests COMMAND opencloud_desired_state_tests)

    add_executable(opencloud_cluster_session_tests tests/test_cluster_session.c)
    target_link_libraries(opencloud_cluster_session_tests PRIVATE opencloud_core)
    target_compile_options(opencloud_cluster_session_tests PRIVATE $<$<C_COMPILER_ID:MSVC>:/UNDEBUG> $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
    add_test(NAME opencloud_cluster_session_tests COMMAND opencloud_cluster_session_tests)

    if(NOT WIN32)
        add_executable(opencloud_transport_tests tests/test_transport.c)
        target_link_libraries(opencloud_transport_tests PRIVATE opencloud_core Threads::Threads)
        target_compile_options(opencloud_transport_tests PRIVATE -UNDEBUG)
        add_test(NAME opencloud_transport_tests COMMAND opencloud_transport_tests)

        add_executable(opencloud_workload_tests tests/test_workload.c)
        target_link_libraries(opencloud_workload_tests PRIVATE opencloud_core)
        target_compile_options(opencloud_workload_tests PRIVATE -UNDEBUG)
        add_test(NAME opencloud_workload_tests COMMAND opencloud_workload_tests)

        add_executable(opencloud_workload_manager_tests tests/test_workload_manager.c)
        target_link_libraries(opencloud_workload_manager_tests PRIVATE opencloud_core)
        target_compile_options(opencloud_workload_manager_tests PRIVATE -UNDEBUG)
        add_test(NAME opencloud_workload_manager_tests COMMAND opencloud_workload_manager_tests)

        add_executable(opencloud_workload_service_tests tests/test_workload_service.c)
        target_link_libraries(opencloud_workload_service_tests PRIVATE opencloud_core Threads::Threads)
        target_compile_options(opencloud_workload_service_tests PRIVATE -UNDEBUG)
        add_test(NAME opencloud_workload_service_tests COMMAND opencloud_workload_service_tests)
        set_tests_properties(opencloud_workload_service_tests PROPERTIES TIMEOUT 30)

        add_executable(opencloud_cluster_service_tests tests/test_cluster_service.c)
        target_link_libraries(opencloud_cluster_service_tests PRIVATE opencloud_core Threads::Threads)
        target_compile_options(opencloud_cluster_service_tests PRIVATE -UNDEBUG)
        add_test(NAME opencloud_cluster_service_tests COMMAND opencloud_cluster_service_tests)
        set_tests_properties(opencloud_cluster_service_tests PROPERTIES TIMEOUT 30)
    endif()
endif()

install(TARGETS opencloud RUNTIME DESTINATION bin)
