cmake_minimum_required(VERSION 3.20)
project(MatchingEngine CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(engine src/main.cpp src/OrderBook.cpp)

# GoogleTest, pinned to a release tag (CI reads the tag from this line).
set(GTEST_TAG v1.18.0)
include(FetchContent)
FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG ${GTEST_TAG}
    GIT_SHALLOW TRUE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()
include(GoogleTest)

add_executable(matching_tests tests/matching_tests.cpp src/OrderBook.cpp)
target_include_directories(matching_tests PRIVATE src)
target_link_libraries(matching_tests PRIVATE GTest::gtest_main)
gtest_discover_tests(matching_tests)

# Concurrency demo: its own target (it has its own main), not a ctest test.
find_package(Threads REQUIRED)
add_executable(concurrency_demo src/concurrency_demo.cpp)
target_link_libraries(concurrency_demo PRIVATE Threads::Threads)

add_executable(queue_benchmark src/queue_benchmark.cpp)
target_include_directories(queue_benchmark PRIVATE src)
target_link_libraries(queue_benchmark PRIVATE Threads::Threads)

# Uses the x86 rdtsc instruction, so it is only built for x86.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|x86|i[3-6]86)$")
    add_executable(contention_benchmark src/contention_benchmark.cpp)
    target_include_directories(contention_benchmark PRIVATE src)
    target_link_libraries(contention_benchmark PRIVATE Threads::Threads)
endif()

add_executable(spsc_tests tests/spsc_tests.cpp)
target_include_directories(spsc_tests PRIVATE src)
target_link_libraries(spsc_tests PRIVATE GTest::gtest_main Threads::Threads)
# A broken queue tends to spin forever, so fail instead of hanging.
gtest_discover_tests(spsc_tests PROPERTIES TIMEOUT 60)
