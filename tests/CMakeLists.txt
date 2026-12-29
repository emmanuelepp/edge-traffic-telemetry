set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.14.0
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS NAMES GTest)
FetchContent_MakeAvailable(googletest)
include(GoogleTest)

add_executable(traffic_tests
  test_capture.cpp
  test_color.cpp
  test_config.cpp
  test_counter.cpp
  test_frame_clock.cpp
  test_preprocess.cpp
  test_postprocess.cpp
  test_publisher.cpp
  test_reference.cpp
  test_report.cpp
  test_road.cpp
  test_tracker.cpp)
target_link_libraries(traffic_tests PRIVATE traffic_core GTest::gtest_main)
target_compile_definitions(traffic_tests PRIVATE PROJECT_ROOT="${PROJECT_SOURCE_DIR}")
if(TARGET traffic_gpu)
  target_sources(traffic_tests PRIVATE
    test_detector.cpp
    test_engine.cpp
    test_gpu.cpp)
  target_link_libraries(traffic_tests PRIVATE traffic_gpu)
endif()
gtest_discover_tests(traffic_tests)
