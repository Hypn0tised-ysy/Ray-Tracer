#ifndef CUDA_CAMERA_H
#define CUDA_CAMERA_H

#include "cuda_math.h"
#include <cuda_runtime.h>

/*
================================================================================
CUDA CAMERA - GPU相机实现
================================================================================

性能优化策略:
1. **分层采样**: 避免锯齿，以及快速收敛
   - sqrt_spp × sqrt_spp网格分割像素
   - 每个格子添加小的随机抖动
   - L1缓存友好: 采样参数驻留在寄存器中

2. **景深(DOF)**: 相机光圈模拟
   - 圆形光圈上的随机点采样
   - 每个样本一条光线
   - 并行执行: 不同线程计算不同样本

3. **无动态创建**: 所有参数在内核启动时设置
   - 常数内存存储相机参数
   - 启动后无需同步或数据传输
   - GPU完全独立执行

GPU并行模式:
- 每个线程(x, y, sample_id) -> 1条光线
- 线程间无依赖
- 光线生成O(1)操作

================================================================================
*/

// ============================================================================
// ORTHONORMAL BASIS - 正交坐标系
// ============================================================================
struct OrthoNormalBasis {
    vec3 u, v, w;

    __host__ __device__ __forceinline__
    OrthoNormalBasis() {}

    __host__ __device__ __forceinline__
    OrthoNormalBasis(const vec3& w_in) {
        w = w_in.unit_vector();
        
        // 选择一个不平行于w的向量
        vec3 a = (fabs(w.x()) < 0.9) ? vec3(1, 0, 0) : vec3(0, 1, 0);
        v = a.cross(w).unit_vector();
        u = w.cross(v);
    }

    // 将向量从标准坐标系转换到本地坐标系
    __host__ __device__ __forceinline__
    vec3 local(const vec3& a) const {
        return a[0] * u + a[1] * v + a[2] * w;
    }
};

// ============================================================================
// GPU CAMERA 结构
// ============================================================================
struct GPUCamera {
    point3 lookfrom;
    point3 lookat;
    vec3 up;
    
    double vfov;
    double aspect_ratio;
    int image_width;
    int image_height;
    
    // 计算出的相机参数
    double viewport_height;
    double viewport_width;
    vec3 u, v, w;
    point3 center;
    vec3 pixel_delta_u;
    vec3 pixel_delta_v;
    point3 pixel00_loc;
    
    double focus_dist;
    double defocus_angle;
    double defocus_radius;
    vec3 defocus_disk_u;
    vec3 defocus_disk_v;
    
    color3 background;
    int sqrt_spp;
    int max_depth;

    __host__ __device__
    GPUCamera() {}

    // CPU端初始化
    __host__
    void initialize() {
        // 计算视口高度
        double theta = degrees_to_radians(vfov);
        double h = tan(theta / 2.0);
        viewport_height = 2.0 * h * focus_dist;
        viewport_width = viewport_height * aspect_ratio;

        // 计算基向量
        w = (lookfrom - lookat).unit_vector();
        u = up.cross(w).unit_vector();
        v = w.cross(u);

        // 计算视口角点 - 视口应该沿观看方向放置
        center = lookfrom;
        
        // 焦点处的视口中心 (沿w方向距离focus_dist处)
        point3 focal_point = center - focus_dist * w;
        
        vec3 viewport_u = viewport_width * u;
        vec3 viewport_v = viewport_height * (-v);

        pixel_delta_u = viewport_u / image_width;
        pixel_delta_v = viewport_v / image_height;

        pixel00_loc = focal_point - 0.5 * viewport_u - 0.5 * viewport_v;

        // 景深(DOF)
        double defocus_radius_calc = focus_dist * tan(degrees_to_radians(defocus_angle / 2.0));
        defocus_radius = defocus_radius_calc;
        defocus_disk_u = defocus_radius * u;
        defocus_disk_v = defocus_radius * v;

        sqrt_spp = (int)sqrt(100);  // 假设100 spp
    }

    // GPU端: 获取采样光线
    __device__ __forceinline__
    Ray get_ray(int px, int py, int sx, int sy, curandState* rand_state) const {
        // 分层采样偏移
        double grid_offset_x = ((double)sx + curand_uniform_double(rand_state)) / sqrt_spp - 0.5;
        double grid_offset_y = ((double)sy + curand_uniform_double(rand_state)) / sqrt_spp - 0.5;

        vec3 pixel_offset = grid_offset_x * pixel_delta_u + grid_offset_y * pixel_delta_v;
        point3 pixel_sample = pixel00_loc + 
                             ((double)px + 0.5) * pixel_delta_u + 
                             ((double)py + 0.5) * pixel_delta_v + 
                             pixel_offset;

        // 景深: 随机光圈点
        point3 ray_origin = center;
        if (defocus_radius > 0) {
            double r = sqrt(curand_uniform_double(rand_state));
            double theta = 2.0 * M_PI * curand_uniform_double(rand_state);
            point3 disk_offset = r * cos(theta) * defocus_disk_u + r * sin(theta) * defocus_disk_v;
            ray_origin = center + disk_offset;
        }

        vec3 ray_direction = (pixel_sample - ray_origin).unit_vector();

        return Ray(ray_origin, ray_direction);
    }
};

// ============================================================================
// CPU端相机数据管理
// ============================================================================
class CameraData {
public:
    GPUCamera camera_d;
    curandState* rand_states_d;
    int num_threads;

    __host__
    CameraData() : rand_states_d(nullptr), num_threads(0) {}

    __host__
    ~CameraData() {
        if (rand_states_d != nullptr) {
            cudaFree(rand_states_d);
        }
    }

    __host__
    void initialize(const GPUCamera& camera, int width, int height, int spp) {
        camera_d = camera;
        camera_d.initialize();
        num_threads = width * height * spp;

        // 为每个线程分配随机状态
        if (rand_states_d != nullptr) {
            cudaFree(rand_states_d);
        }
        cudaMalloc((void**)&rand_states_d, num_threads * sizeof(curandState));

        // 初始化随机数生成器(在内核中)
        // init_rand_states_kernel<<<blocks, threads>>>(rand_states_d, num_threads, seed);
    }

    __host__
    curandState* get_rand_states() {
        return rand_states_d;
    }

    __host__
    int get_num_threads() const {
        return num_threads;
    }
};

/*
GPU/CUDA渲染内核集成点:

在主渲染内核(见cuda_ray_tracing_kernel.cu)中使用:

__global__ void ray_tracing_kernel(
    const GPUCamera camera,
    const GPUBVHTree bvh,
    const GeometryData geom,
    const MaterialData materials,
    curandState* rand_states,
    uchar4* output_image,
    ...
) {
    // 计算像素坐标
    int px = blockIdx.x * blockDim.x + threadIdx.x;
    int py = blockIdx.y * blockDim.y + threadIdx.y;
    int sample_id = blockIdx.z * blockDim.z + threadIdx.z;
    
    if (px >= camera.image_width || py >= camera.image_height) return;
    
    // 获取随机状态
    int thread_idx = py * camera.image_width + px;
    curandState* state = &rand_states[thread_idx];
    
    // 生成光线
    Ray ray = camera.get_ray(px, py, 0, 0, state);
    
    // 路径追踪: ray_color(ray, camera.max_depth, ...)
    // 结果写入output_image[pixel_idx]
}
*/

#endif  // CUDA_CAMERA_H
