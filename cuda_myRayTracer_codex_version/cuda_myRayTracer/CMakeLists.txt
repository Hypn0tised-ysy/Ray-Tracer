cmake_minimum_required(VERSION 3.18...4.1)

project("RayTracing the next week" LANGUAGES CXX)
# C++ language standard
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(CheckLanguage)
check_language(CUDA)
if (CMAKE_CUDA_COMPILER)
  enable_language(CUDA)
  set(CMAKE_CUDA_STANDARD 17)
  set(CMAKE_CUDA_STANDARD_REQUIRED ON)
  if (NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
    set(CMAKE_CUDA_ARCHITECTURES native)
  endif()
else()
  message(WARNING "CUDA compiler/toolchain was not detected. CUDA targets will be skipped.")
endif()

# Source
set ( EXTERNAL
  src/external/stb_image.h
)

file(GLOB SOURCE_ONEWEEKEND "src/inOneWeekend/*.cpp" "src/inOneWeekend/*.h")
file(GLOB SOURCE_NEXTWEEK "src/nextWeek/*.cpp" "src/nextWeek/*.h")
file(GLOB SOURCE_RESTOFYOURLIFE "src/restOfYourLife/*.cpp" "src/restOfYourLife/*.h")
file(GLOB SOURCE_CUDA_RESTOFYOURLIFE
  "src/cuda_restOfYourLife_ai_version/*.cu"
  "src/cuda_restOfYourLife_ai_version/*.cuh"
  "src/cuda_restOfYourLife_ai_version/*.h"
)

include_directories(src)

# Executables
if (SOURCE_ONEWEEKEND)
  add_executable(inOneWeekend ${EXTERNAL} ${SOURCE_ONEWEEKEND})
endif()

if (SOURCE_NEXTWEEK)
  add_executable(nextWeek ${EXTERNAL} ${SOURCE_NEXTWEEK})
endif()

if (SOURCE_RESTOFYOURLIFE)
  add_executable(restOfYourLife ${EXTERNAL} ${SOURCE_RESTOFYOURLIFE})
endif()

if (CMAKE_CUDA_COMPILER AND SOURCE_CUDA_RESTOFYOURLIFE)
  add_executable(cuda_restOfYourLife_ai_version ${SOURCE_CUDA_RESTOFYOURLIFE})
  target_include_directories(cuda_restOfYourLife_ai_version PRIVATE src)
  target_compile_features(cuda_restOfYourLife_ai_version PRIVATE cxx_std_17)
  target_compile_definitions(cuda_restOfYourLife_ai_version PRIVATE
    CUDA_REST_OF_YOUR_LIFE_PROJECT_ROOT="${CMAKE_SOURCE_DIR}"
  )
  set_target_properties(cuda_restOfYourLife_ai_version PROPERTIES
    CUDA_SEPARABLE_COMPILATION ON
  )
endif()

# Specific compiler flags below. We're not going to add options for all possible compilers, but if
# you're new to CMake (like we are), the following may be a helpful example if you're using a
# different compiler or want to set different compiler options.

message (STATUS "Compiler ID: " ${CMAKE_CXX_COMPILER_ID})
message (STATUS "Release flags: " ${CMAKE_CXX_FLAGS_RELEASE})
message (STATUS "Debug flags: " ${CMAKE_CXX_FLAGS_DEBUG})

if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    # /wd #### - Disable warning
    # /we #### - treat warning as error
    add_compile_options(
      "$<$<COMPILE_LANGUAGE:CXX>:/W4>"
      "$<$<COMPILE_LANGUAGE:CXX>:/we4265>"
      "$<$<COMPILE_LANGUAGE:CXX>:/we5204>"
      "$<$<COMPILE_LANGUAGE:CXX>:/wd4100>"
    )
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(
      "$<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor>"
      "$<$<COMPILE_LANGUAGE:CXX>:-Wreorder>"
      "$<$<COMPILE_LANGUAGE:CXX>:-Wmaybe-uninitialized>"
      "$<$<COMPILE_LANGUAGE:CXX>:-Wunused-variable>"
    )
elseif (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(
      "$<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor>"
      "$<$<COMPILE_LANGUAGE:CXX>:-Wreorder>"
      "$<$<COMPILE_LANGUAGE:CXX>:-Wsometimes-uninitialized>"
      "$<$<COMPILE_LANGUAGE:CXX>:-Wunused-variable>"
    )
endif()
