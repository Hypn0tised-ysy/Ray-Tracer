if(NOT DEFINED RENDERER)
  message(FATAL_ERROR "Missing required RENDERER variable")
endif()

function(check_clean_allocation_error label expected_width expected_reason)
  execute_process(
    COMMAND ${ARGN}
    OUTPUT_VARIABLE render_stdout
    ERROR_VARIABLE render_stderr
    RESULT_VARIABLE render_result
  )

  if(render_result STREQUAL "0")
    message(FATAL_ERROR "${label} unexpectedly succeeded")
  endif()
  if(NOT render_result MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR
      "${label} ended abnormally with result '${render_result}'.\nStderr:\n${render_stderr}")
  endif()
  if(NOT render_stdout STREQUAL "")
    message(FATAL_ERROR
      "${label} wrote to stdout:\n${render_stdout}")
  endif()

  string(FIND "${render_stderr}" "${expected_width}" width_position)
  if(width_position EQUAL -1)
    message(FATAL_ERROR
      "${label} did not report the requested width '${expected_width}'.\nStderr:\n${render_stderr}")
  endif()
  string(FIND "${render_stderr}" "${expected_reason}" reason_position)
  if(reason_position EQUAL -1)
    message(FATAL_ERROR
      "${label} did not report '${expected_reason}'.\nStderr:\n${render_stderr}")
  endif()
endfunction()

check_clean_allocation_error(
  "Invalid film capacity" "2147483647" "std::length_error"
  "${RENDERER}" 2147483647 1 1 1
)

if(NOT DEFINED RUN_ADDRESS_LIMIT_TEST)
  set(RUN_ADDRESS_LIMIT_TEST ON)
endif()

if(RUN_ADDRESS_LIMIT_TEST)
  if(NOT CMAKE_HOST_UNIX)
    message(FATAL_ERROR "Address-space allocation test requires a Unix host")
  endif()
  check_clean_allocation_error(
    "Out-of-memory film allocation" "2048" "std::bad_alloc"
    /bin/sh "${CMAKE_CURRENT_LIST_DIR}/run_with_address_limit.sh" 98304
    "${RENDERER}" 2048 1 1 1
  )
else()
  message(STATUS
    "Skipping address-space allocation case because UBSan/ASan shadow memory conflicts with RLIMIT_AS")
endif()

message(STATUS
  "Film capacity and memory allocation failures exit cleanly without stdout")
