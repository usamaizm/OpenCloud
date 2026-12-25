cmake_minimum_required(VERSION 3.16)

project(OpenCloud
    VERSION 0.1.0
    DESCRIPTION "A lightweight platform for heterogeneous cloud infrastructure"
    LANGUAGES C
)

include(CTest)
find_package(OpenSSL 1.1.1 REQUIRED COMPONENTS Crypto SSL)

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
    src/platform/platform.c
)
target_include_directories(opencloud_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(opencloud_core PUBLIC c_std_17)
target_link_libraries(opencloud_core PUBLIC OpenSSL::Crypto OpenSSL::SSL)

if(MSVC)
    target_compile_options(opencloud_core PRIVATE /W4)
else()
    target_compile_options(opencloud_core PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion -Wshadow
    )
endif()

add_executable(opencloud cli/main.c)
target_link_libraries(opencloud PRIVATE opencloud_core)

if(BUILD_TESTING)
    add_executable(opencloud_core_tests tests/test_core.c)
    target_link_libraries(opencloud_core_tests PRIVATE opencloud_core)
    add_test(NAME opencloud_core_tests COMMAND opencloud_core_tests)
endif()

install(TARGETS opencloud RUNTIME DESTINATION bin)
