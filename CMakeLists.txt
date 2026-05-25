cmake_minimum_required(VERSION 3.16)

project(Pegasus
    VERSION 2.0.0
    DESCRIPTION "High-Performance Limit Order Book System"
    LANGUAGES CXX
)

# C++17 is required
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compiler flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0 -DDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -DNDEBUG")

# Threading support
find_package(Threads REQUIRED)

# Option to build tests
option(PEGASUS_BUILD_TESTS "Build test suite" ON)
option(PEGASUS_BUILD_BENCHMARKS "Build benchmarks" ON)
option(PEGASUS_BUILD_EXAMPLES "Build example applications" ON)

# Include directories
include_directories(${PROJECT_SOURCE_DIR}/include)

#==============================================================================
# Core Library
#==============================================================================

set(PEGASUS_CORE_SOURCES
    src/core/order.cpp
    src/core/limit.cpp
    src/core/orderbook.cpp
    src/core/orderbookmanager.cpp
)

set(PEGASUS_CORE_HEADERS
    include/order.h
    include/limit.h
    include/orderbook.h
    include/orderbookmanager.h
    include/threadpool.h
)

# Static library
add_library(pegasus_core STATIC ${PEGASUS_CORE_SOURCES} ${PEGASUS_CORE_HEADERS})
target_include_directories(pegasus_core PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(pegasus_core PUBLIC Threads::Threads)

# Add alias for cleaner usage
add_library(Pegasus::Core ALIAS pegasus_core)

#==============================================================================
# Main Test Executable
#==============================================================================

add_executable(pegasus src/examples/main.cpp)
target_link_libraries(pegasus PRIVATE pegasus_core)

#==============================================================================
# Multi-threaded Example
#==============================================================================

if(PEGASUS_BUILD_EXAMPLES)
    add_executable(pegasus_mt src/examples/main_mt.cpp)
    target_link_libraries(pegasus_mt PRIVATE pegasus_core)
    
    add_executable(crypto_book src/examples/crypto_book.cpp)
    target_link_libraries(crypto_book PRIVATE pegasus_core)
    
    # Threading examples
    add_executable(pegasus_basic_mt src/threading/basic_mt.cpp)
    target_link_libraries(pegasus_basic_mt PRIVATE pegasus_core)
    
    add_executable(pegasus_simple_mt src/threading/simple_mt.cpp)
    target_link_libraries(pegasus_simple_mt PRIVATE pegasus_core)
endif()

#==============================================================================
# Benchmark Executable
#==============================================================================

if(PEGASUS_BUILD_BENCHMARKS)
    add_executable(pegasus_benchmark 
        src/benchmark/benchmark.cpp
        src/benchmark/benchmark_orders.cpp
        src/benchmark/benchmark_results.cpp
        src/benchmark/benchmark_runner.cpp
    )
    target_include_directories(pegasus_benchmark PRIVATE 
        ${PROJECT_SOURCE_DIR}/include
        ${PROJECT_SOURCE_DIR}/src/benchmark
    )
    target_link_libraries(pegasus_benchmark PRIVATE pegasus_core)
endif()

#==============================================================================
# Unit Tests (Google Test)
#==============================================================================

if(PEGASUS_BUILD_TESTS)
    # Try to find Google Test
    find_package(GTest QUIET)
    
    if(GTest_FOUND)
        message(STATUS "Found Google Test, building unit tests")
        
        enable_testing()
        
        add_executable(pegasus_tests
            tests/test_order.cpp
            tests/test_limit.cpp
            tests/test_orderbook.cpp
            tests/test_matching.cpp
        )
        target_link_libraries(pegasus_tests 
            PRIVATE 
            pegasus_core 
            GTest::gtest 
            GTest::gtest_main
        )

        if(GTest_DIR)
            get_filename_component(GTEST_CMAKE_PARENT_DIR "${GTest_DIR}" DIRECTORY)
            get_filename_component(GTEST_LIBRARY_DIR "${GTEST_CMAKE_PARENT_DIR}" DIRECTORY)
            set_target_properties(pegasus_tests PROPERTIES BUILD_RPATH "${GTEST_LIBRARY_DIR}")
        endif()
        
        include(GoogleTest)
        gtest_discover_tests(pegasus_tests)
    else()
        message(STATUS "Google Test not found, using built-in tests only")
    endif()
endif()

#==============================================================================
# Installation
#==============================================================================

install(TARGETS pegasus_core
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
)

install(FILES ${PEGASUS_CORE_HEADERS}
    DESTINATION include/pegasus
)

install(TARGETS pegasus pegasus_benchmark
    RUNTIME DESTINATION bin
)

#==============================================================================
# Package Config
#==============================================================================

include(CMakePackageConfigHelpers)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/PegasusConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

#==============================================================================
# Summary
#==============================================================================

message(STATUS "")
message(STATUS "Pegasus Order Book System v${PROJECT_VERSION}")
message(STATUS "========================================")
message(STATUS "Build type:        ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Standard:      ${CMAKE_CXX_STANDARD}")
message(STATUS "Build tests:       ${PEGASUS_BUILD_TESTS}")
message(STATUS "Build benchmarks:  ${PEGASUS_BUILD_BENCHMARKS}")
message(STATUS "Build examples:    ${PEGASUS_BUILD_EXAMPLES}")
message(STATUS "")
