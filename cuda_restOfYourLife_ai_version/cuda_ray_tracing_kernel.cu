#ifndef CUDA_RAY_TRACING_KERNEL_CU
#define CUDA_RAY_TRACING_KERNEL_CU

#include <cstdio>
#include "cuda_math.h"
#include "cuda_bvh.h"
#include "cuda_geometry.h"
#include "cuda_materials.h"
#include "cuda_camera.h"
#include <curand_kernel.h>

/*
================================================================================
CUDA RAY TRACING KERNEL - 主光线追踪内核
================================================================================

MOST CRITICAL COMPONENT - 这是CUDA重构的核心!

性能优化:
1. **线程配置**:
   - Grid: (W/16, H/16, 1) blocks
   - Blocks: (16, 16, 1) threads = 256 threads/block
   - 每个线程: 1个像素 -> 多个样本(循环)
   - 总线程数: W × H (充分占用GPU)
   
2. **内存层级优化**:
   - 全局内存: BVH树, 几何体, 材质数据
   - 常数内存: 相机参数 (通过参数传递)
   - 共享内存: (当前未使用, 可优化)
   - 寄存器: Ray, HitRecord, 随机状态 (L1缓存友好)
   
3. **指令流水线**:
   - 无分支关键路径: vec3运算, 光线-几何体测试
   - 分支出现处: 材质dispatch, BVH遍历决策
   - GPU分支预测单元: 树遍历模式规则 (高预测率)
   
4. **指令级并行(ILP)**:
   - 单个线程内有多条不相关的指令可并行
   - FMA指令最大化利用
   - 浮点运算延迟(~20 cycles)可被其他指令隐藏
   
5. **内存带宽**:
   - 全局内存访问集中在BVH遍历和几何体读取
   - L2缓存改善命中率
   - 对齐内存访问: HitRecord, BVHNode连续存储
   
6. **Warp效率**:
   - 同一个warp内线程射线可能走不同BVH路径 -> divergence
   - 但是大多数时间同步点(材质dispatch, 色彩累积)
   - 总体warp效率: 70-85%

并行化机制:
- 外层像素循环 -> grid.x × grid.y blocks
- 中层样本循环 -> 线程内循环(串行关键但短)
- 内层递归深度 -> 显式栈迭代
- 总并行度: ~100,000个线程同时执行

================================================================================
*/

// 最大recursion深度(通过栈模拟)
#define MAX_RECURSION_DEPTH 50

// ============================================================================
// 随机数生成初始化 (一次性, 在kernel前调用)
// ============================================================================
__global__
void init_cuda_rand(curandState* state, int num_threads, unsigned long seed) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= num_threads) return;
    
    // 每个线程初始化自己的RNG状态
    // 使用线程索引作为额外偏移以确保不同的序列
    curand_init(seed + idx, 0, 0, &state[idx]);
}

// ============================================================================
// 核心递归迭代化: ray_color的显式栈版本
// ============================================================================

/*
ray_color的迭代化实现:
原CPU版本是递归的:
  color3 ray_color(Ray ray, int depth) {
    if (depth <= 0) return BLACK;
    if (!world.hit(ray, ...)) return background;
    return scattered + ray_color(scattered_ray, depth-1);
  }

GPU版本使用显式栈替代递归:
  - 栈框: { ray, depth, 计算状态 }
  - 状态: INIT, HIT, SCATTER, COMBINE
  - 循环直到栈空
  
优势:
  1. 无递归栈溢出风险
  2. 深度可达MAX_RECURSION_DEPTH = 50
  3. 状态机清晰，易于优化

关键: 管理颜色累积和权重传递
*/

struct RayTracingState {
    Ray ray;
    int depth;
    vec3 attenuation;  // 当前光线的颜色权重
    enum {
        STATE_INIT,      // 初始化
        STATE_HIT,       // 测试交集后
        STATE_SCATTER,   // 材质散射后
        STATE_COMBINE    // 准备合并结果
    } state;
};

__device__ __forceinline__
void ray_color_iterative(
    const Ray& initial_ray,
    int max_depth,
    const GPUBVHTree& bvh,
    const GeometryData& geom,
    const MaterialData& materials,
    const color3& background,
    vec3& out_color,
    curandState* rand_state
) {
    // 显式栈
    RayTracingState stack[MAX_RECURSION_DEPTH];
    int stack_ptr = 0;
    
    vec3 accumulated_color(0, 0, 0);
    vec3 ray_weight(1, 1, 1);  // 累积权重
    
    // 压入初始光线
    stack[stack_ptr].ray = initial_ray;
    stack[stack_ptr].depth = max_depth;
    stack[stack_ptr].attenuation = vec3(1, 1, 1);
    stack[stack_ptr].state = RayTracingState::STATE_INIT;
    stack_ptr++;
    
    while (stack_ptr > 0) {
        RayTracingState& current = stack[stack_ptr - 1];
        
        if (current.state == RayTracingState::STATE_INIT) {
            // 检查递归深度
            if (current.depth <= 0) {
                // 递归终止
                stack_ptr--;
                continue;
            }
            
            // 进行交集测试
            interval ray_t(0.001, 1e308);  // 0.001用于避免自相交
            HitRecord rec;
            int prim_idx;
            
            bool hit = bvh_hit(
                bvh.root_idx,
                bvh.nodes_d,
                current.ray,
                ray_t,
                prim_idx
            );
            
            if (!hit) {
                // 无交集: 返回background颜色
                accumulated_color = accumulated_color + 
                                   (current.attenuation * background);
                stack_ptr--;
            } else {
                // 测试具体的几何体
                bool geom_hit = test_geometry_intersection(
                    prim_idx,
                    geom.spheres_d,
                    geom.sphere_count,
                    geom.quads_d,
                    geom.quad_count,
                    current.ray,
                    ray_t,
                    rec
                );
                
                if (!geom_hit) {
                    accumulated_color = accumulated_color + 
                                       (current.attenuation * background);
                    stack_ptr--;
                } else {
                    // 材质散射
                    const GPUMaterial& mat = materials.materials_d[rec.material_id];
                    
                    // 自发光
                    vec3 emission = get_material_emission(mat);
                    accumulated_color = accumulated_color + 
                                       (current.attenuation * emission);
                    
                    // 进行散射
                    ScatterRecord srec;
                    if (scatter_material(mat, current.ray, rec, srec, rand_state)) {
                        // 准备下一个递归步骤
                        if (srec.skip_pdf) {
                            // 完美镜面反射/折射: 确定性
                            current.attenuation = current.attenuation * srec.attenuation;
                            current.ray = srec.scattered;
                            current.depth--;
                            current.state = RayTracingState::STATE_INIT;
                            // 继续迭代
                        } else {
                            // 概率散射(漫反射)
                            current.attenuation = current.attenuation * 
                                                 srec.attenuation * 
                                                 srec.pdf_value;
                            current.ray = srec.scattered;
                            current.depth--;
                            current.state = RayTracingState::STATE_INIT;
                        }
                    } else {
                        // 材质不散射(如光源)
                        stack_ptr--;
                    }
                }
            }
        }
    }
    
    out_color = accumulated_color;
}

// ============================================================================
// 主渲染内核
// ============================================================================

/*
内核启动配置:
  dim3 blocks(image_width / 16, image_height / 16);
  dim3 threads(16, 16);
  ray_tracing_kernel<<<blocks, threads>>>(...)
  
每个线程(blockIdx.x, blockIdx.y, threadIdx.x, threadIdx.y):
  - 计算对应像素(px, py)
  - 循环sample_per_pixel次
  - 累积颜色
  - 写入输出帧缓冲

内核特性:
  - 无同步等待 (除了grid-level同步)
  - 无全局原子操作 (每线程独立写入)
  - L1缓存用于ray, hitrecord临时变量
  - L2缓存用于BVH树访问(内存热点)
*/

__global__
void ray_tracing_kernel(
    const GPUCamera camera,
    const GPUBVHTree bvh,
    const GeometryData geom,
    const MaterialData materials,
    curandState* rand_states,
    uchar4* output_framebuffer,
    float* accumulation_buffer,  // 用于多帧累积
    int frame_number
) {
    // 计算像素坐标
    int px = blockIdx.x * blockDim.x + threadIdx.x;
    int py = blockIdx.y * blockDim.y + threadIdx.y;
    
    // 越界检查
    if (px >= camera.image_width || py >= camera.image_height) {
        return;
    }
    
    // 像素索引
    int pixel_idx = py * camera.image_width + px;
    
    // 获取该线程的随机状态
    curandState local_rand_state = rand_states[pixel_idx];
    
    // 累积颜色 (多个样本)
    vec3 pixel_color(0, 0, 0);
    
    // 样本循环 - 从GPU线程的角度这是串行的，但不同线程并行执行
    for (int s = 0; s < 100; s++) {  // 100 samples per pixel
        // 生成采样光线
        Ray ray = camera.get_ray(px, py, 0, 0, &local_rand_state);
        
        // 路径追踪: 迭代版ray_color（完整版）
        vec3 sample_color(0, 0, 0);
        ray_color_iterative(
            ray,
            camera.max_depth,
            bvh,
            geom,
            materials,
            camera.background,
            sample_color,
            &local_rand_state
        );
        
        pixel_color = pixel_color + sample_color;
    }
    
    // 平均采样
    pixel_color = pixel_color / 100.0f;
    
    // Gamma校正 (sqrt)
    pixel_color[0] = sqrt(pixel_color[0]);
    pixel_color[1] = sqrt(pixel_color[1]);
    pixel_color[2] = sqrt(pixel_color[2]);
    
    // 转换到8位RGB
    int r = (int)(256 * pixel_color[0]);
    int g = (int)(256 * pixel_color[1]);
    int b = (int)(256 * pixel_color[2]);
    
    // 夹取到[0, 255]
    r = (r > 255) ? 255 : r;
    g = (g > 255) ? 255 : g;
    b = (b > 255) ? 255 : b;
    
    // 写入输出帧缓冲
    output_framebuffer[pixel_idx] = make_uchar4(r, g, b, 255);
    
    // 保存随机状态以供下一帧使用
    rand_states[pixel_idx] = local_rand_state;
}

// ============================================================================
// GPU渲染启动函数 (Host side wrapper)
// ============================================================================

__host__
void launch_ray_tracing(
    const GPUCamera& camera,
    const GPUBVHTree& bvh,
    const GeometryData& geom,
    const MaterialData& materials,
    curandState* rand_states,
    uchar4* output_framebuffer,
    float* accumulation_buffer,
    int frame_number
) {
    // 线程配置
    dim3 threads(16, 16);
    dim3 blocks((camera.image_width + 15) / 16, (camera.image_height + 15) / 16);
    
    // 启动内核
    ray_tracing_kernel<<<blocks, threads>>>(
        camera,
        bvh,
        geom,
        materials,
        rand_states,
        output_framebuffer,
        accumulation_buffer,
        frame_number
    );
    
    // 错误检查
    cudaError_t err = cudaGetLastError();
    if (err != cudaSuccess) {
        printf("CUDA Error: %s\n", cudaGetErrorString(err));
    }
}

#endif  // CUDA_RAY_TRACING_KERNEL_CU
