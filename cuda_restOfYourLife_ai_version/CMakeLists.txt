cmake_minimum_required(VERSION 3.17)
project(CUDA_RayTracer LANGUAGES CUDA CXX)

# CUDA配置
set(CMAKE_CUDA_STANDARD 17)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)
set(CMAKE_CUDA_FLAGS "${CMAKE_CUDA_FLAGS} -O3")

# 对于不同的GPU架构, 取消注释对应行
# Volta (V100): -arch=sm_70
# Turing (RTX 2080): -arch=sm_75
# Ampere (A100/RTX 3000): -arch=sm_80 or -arch=sm_86
# Ada (RTX 4090): -arch=sm_89

set(CMAKE_CUDA_FLAGS "${CMAKE_CUDA_FLAGS} -arch=sm_86 -gencode=arch=compute_86,code=sm_86")

# 可选: 启用优化
if(MSVC)
    set(CMAKE_CUDA_FLAGS "${CMAKE_CUDA_FLAGS} /O2")
else()
    set(CMAKE_CUDA_FLAGS "${CMAKE_CUDA_FLAGS} -O3")
endif()

# 源文件 (只包含 main.cu, cuda_ray_tracing_kernel.cu 通过 #include 包含)
set(SOURCES
    main.cu
)

# 头文件 (不包含 cuda_ray_tracing_kernel.cu, 因为它通过 #include 包含在 main.cu 中)
set(HEADERS
    cuda_math.h
    cuda_bvh.h
    cuda_geometry.h
    cuda_materials.h
    cuda_camera.h
    cuda_pdf.h
    cuda_scene.h
)

# 可执行文件
add_executable(cuda_renderer ${SOURCES} ${HEADERS})

# 编译输出
message(STATUS "CUDA 编译器: ${CMAKE_CUDA_COMPILER}")
message(STATUS "CUDA 标记: ${CMAKE_CUDA_FLAGS}")
