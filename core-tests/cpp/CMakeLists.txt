# The unit tests of the GeoSharPlus core (C++ side). This is a standalone project.
#
# Build and test:
#   cmake -B build && cmake --build build && ctest --test-dir build --output-on-failure
# With AddressSanitizer and UndefinedBehaviorSanitizer:
#   cmake -B build -DGSP_SANITIZE=ON && cmake --build build && ctest --test-dir build
cmake_minimum_required(VERSION 3.21)

# The helper sets the same defaults as for a plugin: on macOS, arm64 and macOS 12.4.
include(${CMAKE_CURRENT_LIST_DIR}/../../core/cpp/cmake/GspNative.cmake)

project(GspCoreTests LANGUAGES CXX)
enable_testing()

option(GSP_SANITIZE "Build the tests with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

# A build folder ignores its own content in git, with each folder name.
if(NOT CMAKE_BINARY_DIR STREQUAL CMAKE_SOURCE_DIR)
  file(WRITE "${CMAKE_BINARY_DIR}/.gitignore" "*\n")
endif()

# The adapter tests use Eigen. The core does not need it.
include(${CMAKE_CURRENT_LIST_DIR}/../../native/cmake/FindOrFetchEigen.cmake)
find_package(Threads REQUIRED)

# Adds a test executable. The core source is a part of each executable, so a test calls
# gsp_call as a normal function.
function(gsp_add_test_executable target)
  add_executable(${target} ${ARGN})
  gsp_add_core(${target})
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  if(GSP_SANITIZE AND NOT MSVC)
    # -fno-sanitize-recover makes each report of a sanitizer stop the test.
    target_compile_options(${target} PRIVATE
      -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -g)
    target_link_options(${target} PRIVATE -fsanitize=address,undefined)
  endif()
endfunction()

# The main executable. An argument selects the test cases whose names start with it.
gsp_add_test_executable(gsp_core_tests
  main.cpp
  test_functions.cpp
  test_bundle.cpp
  test_validation.cpp
  test_reader.cpp
  test_dispatcher.cpp
  test_fuzz.cpp
  test_threads.cpp)
target_link_libraries(gsp_core_tests PRIVATE Threads::Threads)
foreach(group bundle validation reader dispatcher fuzz threads)
  add_test(NAME core.${group} COMMAND gsp_core_tests ${group}.)
endforeach()

# A registry with a fault makes each call fail. These registrations need their own
# executable.
gsp_add_test_executable(gsp_registry_fault_tests test_registry_faults.cpp)
add_test(NAME core.registry_faults COMMAND gsp_registry_fault_tests)

gsp_add_test_executable(gsp_eigen_tests test_eigen.cpp)
target_link_libraries(gsp_eigen_tests PRIVATE Eigen3::Eigen)
add_test(NAME core.eigen COMMAND gsp_eigen_tests)

gsp_add_test_executable(gsp_signature_tests test_signature.cpp)
add_test(NAME core.signature COMMAND gsp_signature_tests)

gsp_add_test_executable(gsp_describe_tests test_describe.cpp)
add_test(NAME core.describe COMMAND gsp_describe_tests)

gsp_add_test_executable(gsp_cache_tests test_cache.cpp)
target_link_libraries(gsp_cache_tests PRIVATE Threads::Threads)
add_test(NAME core.cache COMMAND gsp_cache_tests)

foreach(fault RANGE 0 31)
  set(target "gsp_signature_fault_${fault}")
  gsp_add_test_executable(${target} test_signature_fault.cpp)
  target_compile_definitions(${target} PRIVATE "GSP_SIGNATURE_FAULT=${fault}")
  add_test(NAME "core.signature_fault_${fault}" COMMAND ${target})
endforeach()

set_tests_properties(core.fuzz core.threads PROPERTIES TIMEOUT 600)
