if(NOT DEFINED BUILD_DIR OR NOT DEFINED OBJECT_TARGET OR NOT DEFINED LINK_TARGET)
  message(FATAL_ERROR "Missing required test variables")
endif()

execute_process(
  COMMAND "${CMAKE_COMMAND}" --build "${BUILD_DIR}" --target "${OBJECT_TARGET}"
  RESULT_VARIABLE compile_result
  OUTPUT_VARIABLE compile_stdout
  ERROR_VARIABLE compile_stderr
)

if(NOT compile_result STREQUAL "0")
  message(FATAL_ERROR
    "The medium link probe failed to compile; only linking may fail.\n"
    "Stdout:\n${compile_stdout}\nStderr:\n${compile_stderr}")
endif()

execute_process(
  COMMAND "${CMAKE_COMMAND}" --build "${BUILD_DIR}" --target "${LINK_TARGET}"
  RESULT_VARIABLE link_result
  OUTPUT_VARIABLE link_stdout
  ERROR_VARIABLE link_stderr
)

if(link_result STREQUAL "0")
  message(FATAL_ERROR
    "Expected the constant_medium probe to fail linking, but it linked")
endif()

set(link_output "${link_stdout}\n${link_stderr}")
string(REPLACE "\r" "" normalized_output "${link_output}")
string(REPLACE ";" "<SEMI>" normalized_output "${normalized_output}")
string(REPLACE "\n" ";" link_lines "${normalized_output}")

set(found_expected_symbol FALSE)
foreach(line IN LISTS link_lines)
  if(line MATCHES "undefined reference to")
    if(line MATCHES "^.*undefined reference to `sphere_pdf::sphere_pdf\\(\\)'$")
      set(found_expected_symbol TRUE)
    else()
      message(FATAL_ERROR
        "Unexpected undefined symbol during probe link:\n${line}\n"
        "Full output:\n${link_output}")
    endif()
  endif()

  if(line MATCHES "multiple definition" OR line MATCHES "undefined symbol" OR
     line MATCHES "cannot find" OR line MATCHES "No such file" OR
     line MATCHES "relocation truncated")
    message(FATAL_ERROR
      "Unexpected link error while building probe:\n${line}\n"
      "Full output:\n${link_output}")
  endif()

  if(line MATCHES "error:")
    if(NOT line MATCHES "ld returned 1 exit status" AND
       NOT line MATCHES "linker command failed")
      message(FATAL_ERROR
        "Unexpected error while linking probe:\n${line}\n"
        "Full output:\n${link_output}")
    endif()
  endif()
endforeach()

if(NOT found_expected_symbol)
  message(FATAL_ERROR
    "Probe link failed without the expected undefined symbol "
    "sphere_pdf::sphere_pdf().\nFull output:\n${link_output}")
endif()

message(STATUS
  "KNOWN DEFECT (expected): probe compiled, then link failed only on undefined sphere_pdf::sphere_pdf()")
