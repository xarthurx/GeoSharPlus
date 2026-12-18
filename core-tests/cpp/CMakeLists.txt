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

# Adds the sanitizers to a target if GSP_SANITIZE is on.
function(gsp_sanitize target)
  if(GSP_SANITIZE AND NOT MSVC)
    # -fno-sanitize-recover makes each report of a sanitizer stop the test.
    target_compile_options(${target} PRIVATE
      -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -g)
    get_target_property(type ${target} TYPE)
    if(NOT type STREQUAL "OBJECT_LIBRARY")
      target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
  endif()
endfunction()

# The core is compiled one time, into object files. Each test executable links these
# object files, so a test calls gsp_call as a normal function. An object library is not an
# archive: the linker keeps each object file.
add_library(gsp_core_objects OBJECT)
gsp_add_core(gsp_core_objects)
gsp_sanitize(gsp_core_objects)
# A compiler warning in the core is an error here. A plugin compiles the same sources with
# the same warning level, so the core must give no warning with each supported compiler.
# CMake 3.24 and later use this property.
set_target_properties(gsp_core_objects PROPERTIES COMPILE_WARNING_AS_ERROR ON)

# Adds a test executable from the given sources and the object files of the core.
function(gsp_add_test_executable target)
  add_executable(${target} ${ARGN} $<TARGET_OBJECTS:gsp_core_objects>)
  gsp_core_settings(${target})
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  gsp_sanitize(${target})
  # The tests include the headers of the core, so a warning there is also an error.
  set_target_properties(${target} PROPERTIES COMPILE_WARNING_AS_ERROR ON)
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

# Each function of this file has a signature with one declaration fault. The registry
# reports all faults in one message, so one executable has all these functions.
gsp_add_test_executable(gsp_signature_fault_tests test_signature_fault.cpp)
add_test(NAME core.signature_faults COMMAND gsp_signature_fault_tests)

set_tests_properties(core.fuzz core.threads PROPERTIES TIMEOUT 600)
