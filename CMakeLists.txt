cmake_minimum_required(VERSION 3.20)
project(order_matching_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(engine INTERFACE)
target_include_directories(engine INTERFACE ${CMAKE_SOURCE_DIR}/include)

if(MSVC)
    target_compile_options(engine INTERFACE /W4)
else()
    target_compile_options(engine INTERFACE -Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

add_executable(demo src/main.cpp)
target_link_libraries(demo PRIVATE engine Threads::Threads)

add_executable(benchmark bench/benchmark.cpp)
target_link_libraries(benchmark PRIVATE engine Threads::Threads)

add_executable(tests tests/tests.cpp)
target_link_libraries(tests PRIVATE engine Threads::Threads)
