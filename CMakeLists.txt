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
