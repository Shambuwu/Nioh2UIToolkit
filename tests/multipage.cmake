execute_process(
  COMMAND "${HOST}" "${MODULE}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "Two-page host test failed (${result})")
endif()

set(expected [=[Hints applied: on, Detailed
Alerts applied: on, Priority
Alerts applied: off, All
Hints applied: on, Detailed
]=])
string(REPLACE "\r\n" "\n" output "${output}")
if(NOT output STREQUAL expected)
  message(FATAL_ERROR "Unexpected callback output:\n${output}")
endif()
