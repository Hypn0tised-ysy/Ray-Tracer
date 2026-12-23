if(NOT DEFINED BUILD_DIR OR NOT DEFINED PROBE_TARGET OR NOT DEFINED PROBE)
  message(FATAL_ERROR "Missing required test variables")
endif()

execute_process(
  COMMAND "${CMAKE_COMMAND}" --build "${BUILD_DIR}" --target "${PROBE_TARGET}"
  RESULT_VARIABLE build_result
  OUTPUT_VARIABLE build_stdout
  ERROR_VARIABLE build_stderr
)

if(NOT build_result STREQUAL "0")
  message(FATAL_ERROR
    "Statistics probe failed to build unexpectedly.\n"
    "Stdout:\n${build_stdout}\nStderr:\n${build_stderr}")
endif()

execute_process(
  COMMAND "${PROBE}"
  RESULT_VARIABLE probe_result
  OUTPUT_VARIABLE probe_stdout
  ERROR_VARIABLE probe_stderr
)

message(STATUS "${probe_stdout}")

if(NOT probe_result STREQUAL "42")
  message(FATAL_ERROR
    "Statistics probe did not reproduce the exact expected known defect "
    "(exit code '${probe_result}').\n"
    "Expected direct rate 1-exp(-1) and single-leaf BVH rate 1-exp(-2) "
    "within binomial tolerance.\n"
    "Stdout:\n${probe_stdout}\nStderr:\n${probe_stderr}")
endif()

if(NOT probe_stdout MATCHES "KNOWN_DEFECT:")
  message(FATAL_ERROR
    "Statistics probe returned the known-defect code without the expected "
    "message.\nStdout:\n${probe_stdout}")
endif()

message(STATUS
  "KNOWN DEFECT (expected): direct medium matches 1-exp(-1), single-leaf BVH matches 1-exp(-2)")
