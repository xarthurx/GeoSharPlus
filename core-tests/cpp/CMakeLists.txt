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

# A build folder ignores its own content in git, with each folder name.
if(NOT CMAKE_BINARY_DIR STREQUAL CMAKE_SOURCE_DIR)
  file(WRITE "${CMAKE_BINARY_DIR}/.gitignore" "*\n")
endif()

# The adapter tests use Eigen. The core does not need it.
include(${CMAKE_CURRENT_LIST_DIR}/../../native/cmake/FindOrFetchEigen.cmake)
find_package(Threads REQUIRED)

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

if(GSP_SANITIZE)
  gsp_add_case_replay()

  add_library(gsp_sanitizer_replay_fixture SHARED sanitizer_replay_fixture.cpp
    $<TARGET_OBJECTS:gsp_core_objects>)
  gsp_core_settings(gsp_sanitizer_replay_fixture)
  target_compile_definitions(gsp_sanitizer_replay_fixture PRIVATE GSP_EXPORTS)
  set_target_properties(gsp_sanitizer_replay_fixture PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
  if(APPLE)
    target_link_options(gsp_sanitizer_replay_fixture PRIVATE
      "LINKER:-exported_symbol,_gsp_abi_version"
      "LINKER:-exported_symbol,_gsp_call"
      "LINKER:-exported_symbol,_gsp_free")
  endif()
  gsp_sanitize(gsp_sanitizer_replay_fixture)

  gsp_add_test_executable(gsp_sanitizer_case_files sanitizer_case_files.cpp)
  set(_gsp_sanitizer_cases "${CMAKE_BINARY_DIR}/sanitizer-cases")
  add_test(NAME core.sanitizer_cases
    COMMAND gsp_sanitizer_case_files "${_gsp_sanitizer_cases}")
  set_tests_properties(core.sanitizer_cases PROPERTIES
    FIXTURES_SETUP gsp_sanitizer_cases)

  function(gsp_add_replay_check name folder expected_exit)
    add_test(NAME "core.sanitizer_replay.${name}"
      COMMAND "${CMAKE_COMMAND}"
        "-DREPLAY=$<TARGET_FILE:gsp_case_replay>"
        "-DLIBRARY=$<TARGET_FILE:gsp_sanitizer_replay_fixture>"
        "-DCASES=${_gsp_sanitizer_cases}/${folder}"
        "-DEXPECTED_EXIT=${expected_exit}"
        ${ARGN}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/ExpectCaseReplay.cmake")
    set_tests_properties("core.sanitizer_replay.${name}" PROPERTIES
      ENVIRONMENT
        "ASAN_OPTIONS=abort_on_error=1:symbolize=1;UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1"
      FIXTURES_REQUIRED gsp_sanitizer_cases
      TIMEOUT 20)
  endfunction()

  gsp_add_replay_check(clean clean 0
    "-DREQUIRED_TEXT=summary:")
  gsp_add_replay_check(recorded_oob recorded_oob 1
    "-DREQUIRED_TEXT=heap-buffer-overflow|sanitizer.recorded_oob|case file case.gspb|recorded input")
  gsp_add_replay_check(changed_oob changed_oob 1
    "-DREQUIRED_TEXT=heap-buffer-overflow|sanitizer.changed_oob|case file case.gspb|all values are -1")
  gsp_add_replay_check(signed_overflow signed_overflow 1
    "-DREQUIRED_TEXT=runtime error: signed integer overflow|sanitizer.signed_overflow|case file case.gspb|all values are 2147483647")
  gsp_add_replay_check(status_mismatch status_mismatch 1
    "-DREQUIRED_TEXT=status disagrees|sanitizer.clean|case file case.gspb"
    "-DFORBIDDEN_TEXT=AddressSanitizer|runtime error:")
  gsp_add_replay_check(timeout timeout 1
    "-DREQUIRED_TEXT=did not return within 1 seconds|sanitizer.never_returns|case file case.gspb|recorded input"
    "-DTIMEOUT_SECONDS=1")
  gsp_add_replay_check(timeout_recovery timeout_recovery 1
    "-DREQUIRED_TEXT=did not return within 1 seconds|sanitizer.timeout_on_9|case file 01_timeout/case.gspb|recorded input|summary: 2 case files, 2 functions, 14 changed inputs, 1 failures"
    "-DTIMEOUT_SECONDS=1")
  gsp_add_replay_check(recovery recovery 1
    "-DREQUIRED_TEXT=heap-buffer-overflow|sanitizer.stop_on_7|case file 01_first/case.gspb|recorded input|sanitizer.stop_on_9|case file 03_second/case.gspb|summary: 4 case files, 3 functions, 28 changed inputs, 2 failures")
  gsp_add_replay_check(cache_hit cache_hit 1
    "-DREQUIRED_TEXT=heap-buffer-overflow|sanitizer.cache_hit_oob|case file case.gspb|the value is 1 larger|summary: 1 case files, 1 functions, 13 changed inputs, 1 failures")
  gsp_add_replay_check(assertion assertion 1
    "-DREQUIRED_TEXT=assertion on changed input|sanitizer.assertion|case file case.gspb|the value is 1 larger|summary: 1 case files, 1 functions, 7 changed inputs, 1 failures")
  gsp_add_replay_check(empty empty 2
    "-DREQUIRED_TEXT=cases folder has no .gspb case file")
endif()
