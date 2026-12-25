if(NOT DEFINED RENDERER OR NOT DEFINED OUTPUT_DIR)
  message(FATAL_ERROR "Missing required test variables")
endif()

if(NOT DEFINED MODE)
  set(MODE legacy)
  set(spp 4)
else()
  set(spp 10)
  set(options --sampler "${MODE}")
endif()

function(run_render seed output_file)
  execute_process(
    COMMAND "${RENDERER}" 32 "${spp}" 8 "${seed}" ${options}
    OUTPUT_FILE "${output_file}"
    ERROR_VARIABLE render_stderr
    RESULT_VARIABLE render_result
  )
  if(NOT render_result STREQUAL "0")
    message(FATAL_ERROR
      "Renderer failed for seed ${seed} with result '${render_result}'.\nStderr:\n${render_stderr}")
  endif()
  if(NOT render_stderr MATCHES "Sampler: ${MODE}, requested spp: ${spp}, actual spp: ${spp}")
    message(FATAL_ERROR "Incorrect mode or sample budget: ${render_stderr}")
  endif()
endfunction()

set(first "${OUTPUT_DIR}/repeat_${MODE}_seed_123_a.ppm")
set(second "${OUTPUT_DIR}/repeat_${MODE}_seed_123_b.ppm")
set(different "${OUTPUT_DIR}/repeat_${MODE}_seed_124.ppm")

run_render(123 "${first}")
run_render(123 "${second}")
run_render(124 "${different}")

file(SHA256 "${first}" first_hash)
file(SHA256 "${second}" second_hash)
file(SHA256 "${different}" different_hash)

if(NOT first_hash STREQUAL second_hash)
  message(FATAL_ERROR
    "Same seed produced different output.\n${first_hash}\n${second_hash}")
endif()

if(first_hash STREQUAL different_hash)
  message(FATAL_ERROR "Seed argument did not affect the rendered output")
endif()

message(STATUS "Same-seed output is byte-identical; another seed differs")
