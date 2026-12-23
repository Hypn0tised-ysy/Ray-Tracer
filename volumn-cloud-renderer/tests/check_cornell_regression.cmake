if(NOT DEFINED RENDERER OR NOT DEFINED OUTPUT OR NOT DEFINED EXPECTED_SHA256)
  message(FATAL_ERROR "Missing required test variables")
endif()

file(REMOVE "${OUTPUT}")
execute_process(
  COMMAND "${RENDERER}" 64 4 8 1
  OUTPUT_FILE "${OUTPUT}"
  ERROR_VARIABLE render_stderr
  RESULT_VARIABLE render_result
)

if(NOT render_result STREQUAL "0")
  message(FATAL_ERROR
    "Renderer failed with result '${render_result}'.\nStderr:\n${render_stderr}")
endif()

if(NOT render_stderr MATCHES "Done")
  message(FATAL_ERROR
    "Expected progress diagnostics on stderr; got:\n${render_stderr}")
endif()

file(SHA256 "${OUTPUT}" actual_sha256)
if(NOT actual_sha256 STREQUAL EXPECTED_SHA256)
  message(FATAL_ERROR
    "Regression hash mismatch.\nExpected: ${EXPECTED_SHA256}\nActual:   ${actual_sha256}")
endif()

file(STRINGS "${OUTPUT}" lines)
list(LENGTH lines line_count)
if(NOT line_count EQUAL 4099)
  message(FATAL_ERROR
    "Expected 3 header lines plus 64*64=4096 pixel lines, got ${line_count}")
endif()

list(GET lines 0 header0)
list(GET lines 1 header1)
list(GET lines 2 header2)
if(NOT header0 STREQUAL "P3" OR NOT header1 STREQUAL "64 64" OR
   NOT header2 STREQUAL "255")
  message(FATAL_ERROR
    "Unexpected PPM header: '${header0}' / '${header1}' / '${header2}'")
endif()

message(STATUS
  "Cornell 64x64, 4 spp, depth 8, seed 1 matched ${actual_sha256}")
