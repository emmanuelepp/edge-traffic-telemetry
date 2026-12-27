cmake_minimum_required(VERSION 3.24)
project(edge_traffic_telemetry VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Uses the installed package if there is one; otherwise downloads and builds it.
include(FetchContent)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(yaml-cpp
  GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
  GIT_TAG 0.8.0
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS 0.8)
FetchContent_MakeAvailable(yaml-cpp)

# Everything that runs without a GPU, so it builds and is tested on any machine.
add_library(traffic_core
  src/config.cpp)
target_include_directories(traffic_core PUBLIC include)
target_link_libraries(traffic_core PUBLIC yaml-cpp::yaml-cpp)
target_compile_options(traffic_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(pipeline apps/pipeline.cpp)
target_link_libraries(pipeline PRIVATE traffic_core)
target_compile_options(pipeline PRIVATE -Wall -Wextra -Wpedantic)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
