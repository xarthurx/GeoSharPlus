if(NOT DEFINED REPLAY OR NOT DEFINED LIBRARY OR NOT DEFINED CASES OR
   NOT DEFINED EXPECTED_EXIT)
  message(FATAL_ERROR "The replay test needs REPLAY, LIBRARY, CASES and EXPECTED_EXIT.")
endif()

set(command "${REPLAY}" "${LIBRARY}" "${CASES}")
if(DEFINED TIMEOUT_SECONDS)
  list(APPEND command --timeout-seconds "${TIMEOUT_SECONDS}")
endif()
execute_process(
  COMMAND ${command}
  RESULT_VARIABLE result
  OUTPUT_VARIABLE stdout
  ERROR_VARIABLE stderr)
set(output "${stdout}${stderr}")

if(NOT "${result}" STREQUAL "${EXPECTED_EXIT}")
  message(FATAL_ERROR
    "The replay returned ${result}, expected ${EXPECTED_EXIT}.\n${output}")
endif()

if(DEFINED REQUIRED_TEXT)
  string(REPLACE "|" ";" required_text "${REQUIRED_TEXT}")
  foreach(text IN LISTS required_text)
    string(FIND "${output}" "${text}" found)
    if(found EQUAL -1)
      message(FATAL_ERROR "The replay output lacks '${text}'.\n${output}")
    endif()
  endforeach()
endif()

if(DEFINED FORBIDDEN_TEXT)
  string(REPLACE "|" ";" forbidden_text "${FORBIDDEN_TEXT}")
  foreach(text IN LISTS forbidden_text)
    string(FIND "${output}" "${text}" found)
    if(NOT found EQUAL -1)
      message(FATAL_ERROR "The replay output contains '${text}'.\n${output}")
    endif()
  endforeach()
endif()
