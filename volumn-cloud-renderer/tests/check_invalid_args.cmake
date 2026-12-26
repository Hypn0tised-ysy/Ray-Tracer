if(NOT DEFINED RENDERER)
  message(FATAL_ERROR "Missing required RENDERER variable")
endif()

set(invalid_cases
  "0|4|8|1"
  "64|0|8|1"
  "64|4|0|1"
  "64|4|8|not-a-seed"
  "64|4|8|-1"
  "64|4|8|1|extra"
  "--help"
  "4|--integrator|unknown"
  "4|--scene|sun|--integrator|legacy"
  "4|--scene|unknown"
  "4|--integrator|legacy|--integrator|nee"
  "4|--scene|sun|--sampler"
  "64|4|8|1|--sampler"
  "64|4|8|1|--sampler|unknown"
)

foreach(invalid_case IN LISTS invalid_cases)
  string(REPLACE "|" ";" invalid_args "${invalid_case}")
  execute_process(
    COMMAND "${RENDERER}" ${invalid_args}
    OUTPUT_VARIABLE render_stdout
    ERROR_VARIABLE render_stderr
    RESULT_VARIABLE render_result
  )

  if(render_result STREQUAL "0")
    message(FATAL_ERROR
      "Invalid arguments '${invalid_args}' unexpectedly succeeded")
  endif()
  if(NOT render_stdout STREQUAL "")
    message(FATAL_ERROR
      "Invalid arguments '${invalid_args}' wrote to stdout:\n${render_stdout}")
  endif()
  if(NOT render_stderr MATCHES "Usage:")
    message(FATAL_ERROR
      "Invalid arguments '${invalid_args}' did not print usage to stderr:\n${render_stderr}")
  endif()
endforeach()

message(STATUS "All invalid argument cases exited non-zero without image output")
