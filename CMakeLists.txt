cmake_minimum_required(VERSION 3.24)
project(edge_traffic_telemetry VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Use the installed yaml-cpp, or download it
include(FetchContent)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(yaml-cpp
  GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
  GIT_TAG 0.8.0
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS 0.8)
FetchContent_MakeAvailable(yaml-cpp)
find_package(Threads REQUIRED)
find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc videoio)
find_path(MOSQUITTO_INCLUDE_DIR mosquitto.h REQUIRED)
find_library(MOSQUITTO_LIBRARY mosquitto REQUIRED)

add_library(traffic_core
  src/capture.cpp
  src/color.cpp
  src/config.cpp
  src/counter.cpp
  src/frame_clock.cpp
  src/preprocess.cpp
  src/postprocess.cpp
  src/publisher.cpp
  src/report.cpp
  src/road.cpp
  src/tracker.cpp)
target_include_directories(traffic_core PUBLIC include ${MOSQUITTO_INCLUDE_DIR})
target_link_libraries(traffic_core PUBLIC
  yaml-cpp::yaml-cpp ${OpenCV_LIBS} ${MOSQUITTO_LIBRARY} Threads::Threads ${CMAKE_DL_LIBS})
target_compile_options(traffic_core PRIVATE -Wall -Wextra -Wpedantic)

# Code that needs the GPU, only built where TensorRT is installed
find_package(CUDAToolkit QUIET)
find_package(TensorRT-Enterprise CONFIG QUIET)
if(CUDAToolkit_FOUND AND TensorRT-Enterprise_FOUND)
  message(STATUS "TensorRT ${TensorRT_VERSION} found, building the GPU code")
  add_library(traffic_gpu
    src/detector.cpp
    src/engine.cpp)
  target_link_libraries(traffic_gpu PUBLIC traffic_core TRT::tensorrt CUDA::cudart)
  target_compile_options(traffic_gpu PRIVATE -Wall -Wextra -Wpedantic)

  foreach(app benchmark evaluate pipeline)
    add_executable(${app} apps/${app}.cpp)
    target_link_libraries(${app} PRIVATE traffic_gpu)
    target_compile_options(${app} PRIVATE -Wall -Wextra -Wpedantic)
  endforeach()
else()
  message(STATUS "TensorRT not found, skipping the GPU code")
endif()

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
