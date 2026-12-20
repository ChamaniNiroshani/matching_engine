cmake_minimum_required(VERSION 3.20)
project(MatchingEngine CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(engine src/main.cpp src/OrderBook.cpp)

enable_testing()
add_executable(matching_tests tests/matching_tests.cpp src/OrderBook.cpp)
target_include_directories(matching_tests PRIVATE src)
add_test(NAME matching COMMAND matching_tests)

# Concurrency demo: its own target (it has its own main), not a ctest test.
find_package(Threads REQUIRED)
add_executable(concurrency_demo src/concurrency_demo.cpp)
target_link_libraries(concurrency_demo PRIVATE Threads::Threads)

add_executable(queue_benchmark src/queue_benchmark.cpp)
target_include_directories(queue_benchmark PRIVATE src)
target_link_libraries(queue_benchmark PRIVATE Threads::Threads)

# Uses <windows.h>, <intrin.h> and rdtsc, so it only builds on Windows.
if(WIN32)
    add_executable(contention_benchmark src/contention_benchmark.cpp)
    target_include_directories(contention_benchmark PRIVATE src)
    target_link_libraries(contention_benchmark PRIVATE Threads::Threads)
endif()

add_executable(spsc_tests tests/spsc_tests.cpp)
target_include_directories(spsc_tests PRIVATE src)
target_link_libraries(spsc_tests PRIVATE Threads::Threads)
add_test(NAME spsc COMMAND spsc_tests)
# A broken queue tends to spin forever, so fail instead of hanging.
set_tests_properties(spsc PROPERTIES TIMEOUT 60)
