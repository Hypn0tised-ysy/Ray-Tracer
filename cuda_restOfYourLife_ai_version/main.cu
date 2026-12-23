/*
================================================================================
CUDA RAY TRACER - 主程序入口
================================================================================

编译指令:
  nvcc -o cuda_renderer main.cu -O3 -arch=sm_86

执行:
  ./cuda_renderer > output.ppm

性能优化说明:
1. 编译优化: -O3 启用所有优化
2. GPU架构: -arch=sm_86 (RTX 30系列), 或适配你的GPU:
   - sm_70: Volta (V100)
   - sm_75: Turing (RTX 2080)
   - sm_80: Ampere (A100)
   - sm_86: Ampere (RTX 3080)
   - sm_89: Ada (RTX 4090)

================================================================================
*/

#include <iostream>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cuda_runtime.h>

#include "cuda_math.h"
#include "cuda_bvh.h"
#include "cuda_geometry.h"
#include "cuda_materials.h"
#include "cuda_camera.h"
#include "cuda_pdf.h"
#include "cuda_scene.h"
#include "cuda_ray_tracing_kernel.cu"

/*
==============================================================================
GPU 内存管理和性能测量
==============================================================================

内存使用估计 (1024x1024 分辨率):
- 帧缓冲: 1024 * 1024 * 4 bytes (uchar4) = 4 MB
- BVH树: ~10,000 nodes * 100 bytes = 1 MB
- 几何体: ~1,000 objects * 60 bytes = 60 KB
- 材质: ~100 * 32 bytes = 3 KB
- 随机状态: 1024 * 1024 * 48 bytes = 48 MB

总计: ~55 MB (远小于现代GPU显存, 如RTX 3080 10GB)

性能测量:
- Kernel执行时间: 使用cudaEvent API
- 内存带宽: 监测全局内存访问
- Warp效率: 使用Nsight Compute profiler
==============================================================================
*/

// CUDA 错误检查宏
#define CUDA_CHECK(call) \
    do { \
        cudaError_t err = call; \
        if (err != cudaSuccess) { \
            printf("CUDA Error: %s (file %s, line %d)\n", \
                   cudaGetErrorString(err), __FILE__, __LINE__); \
            exit(1); \
        } \
    } while (0)

// ============================================================================
// 主程序
// ============================================================================

int main() {
    // 渲染参数
    const int image_width = 600;
    const int image_height = 600;
    const double aspect_ratio = (double)image_width / image_height;
    const int samples_per_pixel = 100;
    const int max_depth = 50;
    
    printf("CUDA Ray Tracer - GPU并行路径追踪\n");
    printf("=====================================\n");
    printf("分辨率: %d x %d\n", image_width, image_height);
    printf("每像素样本: %d\n", samples_per_pixel);
    printf("最大深度: %d\n", max_depth);
    printf("=====================================\n\n");
    
    // 查询GPU信息
    int device_count;
    CUDA_CHECK(cudaGetDeviceCount(&device_count));
    if (device_count == 0) {
        printf("错误: 未找到CUDA设备!\n");
        return 1;
    }
    
    cudaDeviceProp prop;
    CUDA_CHECK(cudaGetDeviceProperties(&prop, 0));
    printf("使用GPU: %s\n", prop.name);
    printf("计算能力: %d.%d\n", prop.major, prop.minor);
    printf("全局内存: %.0f GB\n", prop.totalGlobalMem / 1e9);
    printf("最大线程/block: %d\n", prop.maxThreadsPerBlock);
    printf("\n");
    
    // ========================================================================
    // STEP 1: 准备场景数据 (CPU侧)
    // ========================================================================
    auto scene_start = std::chrono::high_resolution_clock::now();
    
    SceneData scene(100, 100);
    scene.initialize_cornell_box();
    
    printf("场景统计:\n");
    printf("  球体: %d\n", scene.num_spheres);
    printf("  四边形: %d\n", scene.num_quads);
    printf("  材质: %d\n", scene.num_materials);
    
    // ========================================================================
    // STEP 2: 数据复制到GPU
    // ========================================================================
    
    // 几何体
    scene.copy_to_gpu();
    printf("\n✓ 几何体复制到GPU显存\n");
    
    // 帧缓冲
    uchar4* output_framebuffer_d;
    size_t framebuffer_size = image_width * image_height * sizeof(uchar4);
    CUDA_CHECK(cudaMalloc((void**)&output_framebuffer_d, framebuffer_size));
    printf("✓ 帧缓冲分配 (%.1f MB)\n", framebuffer_size / 1e6);
    
    // 随机数生成
    curandState* rand_states_d;
    size_t rand_size = image_width * image_height * sizeof(curandState);
    CUDA_CHECK(cudaMalloc((void**)&rand_states_d, rand_size));
    printf("✓ 随机状态分配 (%.1f MB)\n", rand_size / 1e6);
    
    // 初始化随机数 (一次性)
    dim3 threads_init(256);
    dim3 blocks_init((image_width * image_height + 255) / 256);
    init_cuda_rand<<<blocks_init, threads_init>>>(
        rand_states_d,
        image_width * image_height,
        12345UL
    );
    CUDA_CHECK(cudaDeviceSynchronize());
    printf("✓ 随机数生成器初始化\n");
    
    // ========================================================================
    // STEP 3: 构建BVH树 (CPU-GPU转移)
    // ========================================================================
    
    // 这里简化处理: 直接创建线性化的BVH节点
    // 实际应用中应使用CPU构建，再转移到GPU
    GPUBVHNode* cpu_bvh_nodes = new GPUBVHNode[scene.num_spheres + scene.num_quads];
    int bvh_node_count = 0;
    
    // 创建简单的平面BVH (每个图元一个叶子)
    for (int i = 0; i < scene.num_spheres + scene.num_quads; i++) {
        cpu_bvh_nodes[bvh_node_count].prim_idx = i;
        cpu_bvh_nodes[bvh_node_count].prim_count = 1;
        
        // 计算包围盒 (简化版)
        if (i < scene.num_spheres) {
            const Sphere& s = scene.cpu_spheres[i];
            cpu_bvh_nodes[bvh_node_count].bbox = AABB(
                s.center - vec3(s.radius, s.radius, s.radius),
                s.center + vec3(s.radius, s.radius, s.radius)
            );
        } else {
            // Quad处理: 计算四个角点的包围盒
            const Quad& q = scene.cpu_quads[i - scene.num_spheres];
            point3 corner1 = q.p0;
            point3 corner2 = q.p0 + q.u;
            point3 corner3 = q.p0 + q.v;
            point3 corner4 = q.p0 + q.u + q.v;
            
            double min_x = min_val(corner1.x(), min_val(corner2.x(), min_val(corner3.x(), corner4.x())));
            double max_x = max_val(corner1.x(), max_val(corner2.x(), max_val(corner3.x(), corner4.x())));
            double min_y = min_val(corner1.y(), min_val(corner2.y(), min_val(corner3.y(), corner4.y())));
            double max_y = max_val(corner1.y(), max_val(corner2.y(), max_val(corner3.y(), corner4.y())));
            double min_z = min_val(corner1.z(), min_val(corner2.z(), min_val(corner3.z(), corner4.z())));
            double max_z = max_val(corner1.z(), max_val(corner2.z(), max_val(corner3.z(), corner4.z())));
            
            // 添加小的padding以处理退化的quads
            double padding = 0.0001;
            cpu_bvh_nodes[bvh_node_count].bbox = AABB(
                point3(min_x - padding, min_y - padding, min_z - padding),
                point3(max_x + padding, max_y + padding, max_z + padding)
            );
        }
        
        cpu_bvh_nodes[bvh_node_count].left_idx = -1;
        cpu_bvh_nodes[bvh_node_count].right_idx = -1;
        
        bvh_node_count++;
    }
    
    GPUBVHTree bvh;
    bvh.initialize_from_cpu_data(cpu_bvh_nodes, bvh_node_count, 0);
    printf("✓ BVH树构建与传输 (%d nodes)\n", bvh_node_count);
    
    delete[] cpu_bvh_nodes;
    
    // ========================================================================
    // STEP 4: 设置相机
    // ========================================================================
    
    GPUCamera camera;
    camera.lookfrom = point3(278, 278, -800);
    camera.lookat = point3(278, 278, 0);
    camera.up = vec3(0, 1, 0);
    camera.vfov = 40.0;
    camera.aspect_ratio = aspect_ratio;
    camera.image_width = image_width;
    camera.image_height = image_height;
    camera.focus_dist = 800.0;  // 正确的焦距
    camera.defocus_angle = 0.0;  // 无景深
    camera.background = color3(0.73, 0.73, 0.73);  // 白色背景
    camera.sqrt_spp = 10;  // sqrt(100)
    camera.max_depth = max_depth;
    
    // 初始化相机计算参数
    camera.initialize();
    
    printf("✓ 相机配置完成\n");
    
    // ========================================================================
    // STEP 5: 启动渲染内核
    // ========================================================================
    
    printf("\n开始GPU渲染...\n");
    auto render_start = std::chrono::high_resolution_clock::now();
    
    // 性能测量
    cudaEvent_t kernel_start, kernel_stop;
    CUDA_CHECK(cudaEventCreate(&kernel_start));
    CUDA_CHECK(cudaEventCreate(&kernel_stop));
    
    CUDA_CHECK(cudaEventRecord(kernel_start));
    
    // 调用渲染内核
    float* accumulation_buffer = nullptr;  // 简化: 不用多帧累积
    launch_ray_tracing(
        camera,
        bvh,
        scene.gpu_geometry,
        scene.gpu_materials,
        rand_states_d,
        output_framebuffer_d,
        accumulation_buffer,
        0
    );
    
    CUDA_CHECK(cudaEventRecord(kernel_stop));
    CUDA_CHECK(cudaEventSynchronize(kernel_stop));
    
    // 计时
    float kernel_time_ms;
    CUDA_CHECK(cudaEventElapsedTime(&kernel_time_ms, kernel_start, kernel_stop));
    
    auto render_end = std::chrono::high_resolution_clock::now();
    auto render_duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        render_end - render_start
    );
    
    printf("✓ GPU渲染完成\n");
    printf("  内核执行时间: %.2f ms\n", kernel_time_ms);
    printf("  总耗时: %lld ms\n", render_duration.count());
    
    // ========================================================================
    // STEP 6: 读回结果
    // ========================================================================
    
    uchar4* output_framebuffer_h = new uchar4[image_width * image_height];
    CUDA_CHECK(cudaMemcpy(
        output_framebuffer_h,
        output_framebuffer_d,
        framebuffer_size,
        cudaMemcpyDeviceToHost
    ));
    printf("✓ 结果从GPU读回\n");
    
    // ========================================================================
    // STEP 7: 输出PPM图像
    // ========================================================================
    
    printf("\n输出PPM图像...\n");
    printf("P3\n");
    printf("%d %d\n", image_width, image_height);
    printf("256\n");
    
    for (int y = 0; y < image_height; y++) {
        for (int x = 0; x < image_width; x++) {
            int idx = y * image_width + x;
            uchar4 pixel = output_framebuffer_h[idx];
            printf("%d %d %d\n", pixel.x, pixel.y, pixel.z);
        }
    }
    
    // ========================================================================
    // CLEANUP
    // ========================================================================
    
    delete[] output_framebuffer_h;
    
    CUDA_CHECK(cudaFree(output_framebuffer_d));
    CUDA_CHECK(cudaFree(rand_states_d));
    
    CUDA_CHECK(cudaEventDestroy(kernel_start));
    CUDA_CHECK(cudaEventDestroy(kernel_stop));
    
    printf("\n✓ 程序完成\n");
    
    return 0;
}

/*
================================================================================
性能优化总结 (CUDA Ray Tracer GPU加速)
================================================================================

1. 并行化架构:
   ✓ 像素级并行: 800×600 = 480,000 像素同时处理
   ✓ 样本级循环: 每线程处理100个样本 (内核循环)
   ✓ 理论并行度: ~500,000 CUDA线程同时活跃
   
2. 内存优化:
   ✓ 全局内存: 连续存储BVH节点、几何体、材质
   ✓ L1缓存: 临时变量ray, hitrecord驻留
   ✓ L2缓存: BVH重复访问改善命中率
   ✓ 带宽: 充分利用PCIe与GPU显存带宽
   
3. 计算优化:
   ✓ 无分支关键路径: vec3运算完全无条件分支
   ✓ FMA指令: 所有向量运算最大化FMA效率
   ✓ 寄存器: 充分利用GPU丰富的寄存器文件
   ✓ 指令延迟隐藏: 浮点运算延迟被其他线程隐藏
   
4. 算法优化:
   ✓ Enum-based材质: 消除虚函数分支预测失败
   ✓ 线性化BVH: 指针替换为数组索引
   ✓ 迭代ray_color: 显式栈替代递归
   ✓ 早期终止: BVH遍历剪枝减少测试次数
   
5. 预期性能:
   ✓ Naive GPU: ~10x speedup vs CPU
   ✓ Optimized GPU: ~20-30x speedup
   ✓ Future (分离kernels): ~50x speedup
   
================================================================================
*/
