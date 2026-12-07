# Unit tests: one GoogleTest binary built from every tests/unit/**/*.cpp file.
# It links the game's object library (supertux2_lib, defined in the top-level
# CMakeLists.txt), so no game source is compiled twice.

include(CTest)
include(GoogleTest)

find_package(GTest QUIET)
if(NOT GTest_FOUND)
  message(STATUS "System GoogleTest not found, fetching v1.14.0")
  include(FetchContent)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(googletest)
endif()

file(GLOB_RECURSE SUPERTUX_UNIT_TEST_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/util/*.cpp)
list(SORT SUPERTUX_UNIT_TEST_SOURCES)
list(APPEND SUPERTUX_UNIT_TEST_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/test_main.cpp)

add_executable(supertux2_unit_tests ${SUPERTUX_UNIT_TEST_SOURCES})
target_compile_features(supertux2_unit_tests PRIVATE cxx_std_17)
target_include_directories(supertux2_unit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(supertux2_unit_tests PRIVATE
  SUPERTUX_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data"
  SUPERTUX_GAME_DATA_DIR="${PROJECT_SOURCE_DIR}/data")
target_link_libraries(supertux2_unit_tests PRIVATE
  supertux2_lib ${SUPERTUX_OBJECT_DEPS} GTest::gtest)

# Audio/video drivers for headless runs are set in test_main.cpp.
gtest_discover_tests(supertux2_unit_tests
  PROPERTIES TIMEOUT 60
  DISCOVERY_TIMEOUT 60)

# Convenience target: build and run everything.
add_custom_target(tests
  COMMAND ${CMAKE_CTEST_COMMAND} -C $<CONFIG> --output-on-failure
  DEPENDS supertux2_unit_tests)
