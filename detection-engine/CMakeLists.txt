cmake_minimum_required(VERSION 3.16)
project(plagiarism_detector LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(detector_core
  src/json_mini.cpp
  src/tokenizer.cpp
  src/rabin_karp.cpp
  src/winnowing.cpp
  src/inverted_index.cpp
  src/similarity.cpp
  src/graph.cpp
  src/ranking.cpp
  src/engine.cpp
  src/cli.cpp
)
target_include_directories(detector_core PUBLIC include)

if(MSVC)
  target_compile_options(detector_core PRIVATE /W4)
else()
  target_compile_options(detector_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(detector src/main.cpp)
target_link_libraries(detector PRIVATE detector_core)

add_executable(detector_tests tests/test_main.cpp)
target_link_libraries(detector_tests PRIVATE detector_core)

enable_testing()
add_test(NAME detector_tests COMMAND detector_tests)
