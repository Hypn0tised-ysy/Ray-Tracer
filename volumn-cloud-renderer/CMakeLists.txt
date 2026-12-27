cmake_minimum_required(VERSION 3.16)

project(volumn_cloud_renderer LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

set(EXTERNAL_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src/external")

add_library(volume_cloud_core STATIC
  core/core_statics.cpp
  scene/scene.cpp
  integrators/legacy_surface_integrator.cpp
  integrators/surface_path_integrator.cpp
  lights/light.cpp
  shading/bsdf.cpp
  render/render.cpp
  io/stb_image_impl.cpp
)
target_include_directories(volume_cloud_core PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${EXTERNAL_INCLUDE_DIR}"
)

add_executable(volumn-cloud-renderer app/main.cpp)
target_link_libraries(volumn-cloud-renderer PRIVATE volume_cloud_core)

add_executable(odr_dual_tu_test
  tests/odr_a.cpp
  tests/odr_b.cpp
)
target_link_libraries(odr_dual_tu_test PRIVATE volume_cloud_core)
add_test(NAME odr_dual_tu_link COMMAND odr_dual_tu_test)

add_executable(m1_components_test tests/m1_components_test.cpp)
target_link_libraries(m1_components_test PRIVATE volume_cloud_core)
add_test(NAME m1_film_camera_integrator_contract COMMAND m1_components_test)

# Only the known link defect stays outside the normal build. The statistical
# probe below is now a positive regression, with its own test-only PDF stub.
add_library(medium_link_probe_object OBJECT EXCLUDE_FROM_ALL
  tests/expected_fail_medium_link.cpp
)
target_link_libraries(medium_link_probe_object PRIVATE volume_cloud_core)

add_executable(medium_link_probe EXCLUDE_FROM_ALL
  $<TARGET_OBJECTS:medium_link_probe_object>
)
target_link_libraries(medium_link_probe PRIVATE volume_cloud_core)

add_executable(medium_statistics_probe
  tests/medium_statistics.cpp
)
target_link_libraries(medium_statistics_probe PRIVATE volume_cloud_core)

add_test(NAME cornell_64x64_4spp_depth8_regression
  COMMAND "${CMAKE_COMMAND}"
    "-DRENDERER=$<TARGET_FILE:volumn-cloud-renderer>"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/cornell_64x64_4spp_depth8.ppm"
    "-DEXPECTED_SHA256=5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_cornell_regression.cmake"
)

add_test(NAME same_seed_repeatable
  COMMAND "${CMAKE_COMMAND}"
    "-DRENDERER=$<TARGET_FILE:volumn-cloud-renderer>"
    "-DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_repeatable.cmake"
)

add_test(NAME stratified_seed_repeatable
  COMMAND "${CMAKE_COMMAND}"
    "-DRENDERER=$<TARGET_FILE:volumn-cloud-renderer>"
    "-DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}"
    -DMODE=stratified
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_repeatable.cmake"
)

add_test(NAME invalid_arguments_nonzero_exit
  COMMAND "${CMAKE_COMMAND}"
    "-DRENDERER=$<TARGET_FILE:volumn-cloud-renderer>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_invalid_args.cmake"
)

set(VOLUMN_CLOUD_SANITIZER_BUILD FALSE)
foreach(sanitizer_flags_var
    CMAKE_CXX_FLAGS
    CMAKE_CXX_FLAGS_DEBUG
    CMAKE_CXX_FLAGS_RELEASE
    CMAKE_CXX_FLAGS_RELWITHDEBINFO
    CMAKE_CXX_FLAGS_MINSIZEREL)
  if("${${sanitizer_flags_var}}" MATCHES "-fsanitize=")
    set(VOLUMN_CLOUD_SANITIZER_BUILD TRUE)
  endif()
endforeach()

if(VOLUMN_CLOUD_SANITIZER_BUILD)
  set(ADDRESS_LIMIT_TEST_ARG "-DRUN_ADDRESS_LIMIT_TEST=OFF")
else()
  set(ADDRESS_LIMIT_TEST_ARG "-DRUN_ADDRESS_LIMIT_TEST=ON")
endif()

add_test(NAME film_allocation_errors_exit_cleanly
  COMMAND "${CMAKE_COMMAND}"
    "-DRENDERER=$<TARGET_FILE:volumn-cloud-renderer>"
    "${ADDRESS_LIMIT_TEST_ARG}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_allocation_errors.cmake"
)

add_test(NAME expected_fail_medium_link
  COMMAND "${CMAKE_COMMAND}"
    "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
    "-DOBJECT_TARGET=medium_link_probe_object"
    "-DLINK_TARGET=medium_link_probe"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_medium_link_expected_failure.cmake"
)

add_test(NAME medium_single_leaf_statistics COMMAND medium_statistics_probe)

set_tests_properties(expected_fail_medium_link PROPERTIES
  LABELS "known-defect;expected-failure"
)

foreach(test_name m2_sampling m2_geometry m2_image
                  m3_bsdf m3_light m3_visibility m3_integrator m3_sphere_spawn)
  add_executable(${test_name} tests/${test_name}.cpp)
  target_link_libraries(${test_name} PRIVATE volume_cloud_core)
  add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()

add_test(NAME m3_nee_cli
  COMMAND "${CMAKE_COMMAND}"
    "-DRENDERER=$<TARGET_FILE:volumn-cloud-renderer>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_nee_cli.cmake"
)
