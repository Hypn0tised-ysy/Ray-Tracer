cmake_minimum_required(VERSION 3.16)

project(volumn_cloud_renderer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

set(EXTERNAL_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src/external")

add_library(volume_cloud_core STATIC
  core_statics.cpp
  scene.cpp
  legacy_surface_integrator.cpp
  render.cpp
  stb_image_impl.cpp
)
target_include_directories(volume_cloud_core PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${EXTERNAL_INCLUDE_DIR}"
)

add_executable(volumn-cloud-renderer main.cpp)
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

# Probes inherit the project's compile/link/sanitizer configuration from CMake
# targets, but stay out of the default build so the expected link failure does
# not block normal builds.
add_library(medium_link_probe_object OBJECT EXCLUDE_FROM_ALL
  tests/expected_fail_medium_link.cpp
)
target_link_libraries(medium_link_probe_object PRIVATE volume_cloud_core)

add_executable(medium_link_probe EXCLUDE_FROM_ALL
  $<TARGET_OBJECTS:medium_link_probe_object>
)
target_link_libraries(medium_link_probe PRIVATE volume_cloud_core)

add_executable(medium_statistics_probe EXCLUDE_FROM_ALL
  tests/expected_fail_medium_statistics.cpp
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

add_test(NAME expected_fail_medium_statistics
  COMMAND "${CMAKE_COMMAND}"
    "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
    "-DPROBE_TARGET=medium_statistics_probe"
    "-DPROBE=$<TARGET_FILE:medium_statistics_probe>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_medium_statistics_expected_failure.cmake"
)

set_tests_properties(expected_fail_medium_link expected_fail_medium_statistics
  PROPERTIES
    LABELS "known-defect;expected-failure"
    RESOURCE_LOCK m0_probe_build
)
