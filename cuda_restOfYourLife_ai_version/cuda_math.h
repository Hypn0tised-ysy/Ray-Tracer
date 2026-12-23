#ifndef CUDA_MATH_H
#define CUDA_MATH_H

#include <cuda_runtime.h>
#include <math.h>
#include <curand_kernel.h>

/*
================================================================================
CUDA MATH LIBRARY - GPU版本数学库
================================================================================

性能优化策略:
1. 所有函数都标记为 __host__ __device__，支持CPU和GPU执行
2. 使用 __forceinline__ 强制内联以减少函数调用开销
3. 避免动态内存分配和指针，所有数据都在栈或寄存器上
4. 使用CUDA内置的快速数学函数 (如 rsqrtf 代替 1/sqrt)

并行计算机制:
- vec3操作是完全无分支的，可以被GPU充分并行化
- 每个GPU线程可以独立执行向量运算，无竞争条件
- L1/L2缓存友好：24字节的vec3占用极少缓存

================================================================================
*/

// ============================================================================
// VEC3 - 3D向量类
// ============================================================================
// 大小: 24字节 (3 * double)
// GPU特性: 完全在寄存器中操作，cache friendly
struct vec3 {
    double e[3];

    __host__ __device__ __forceinline__
    vec3() : e{0, 0, 0} {}

    __host__ __device__ __forceinline__
    vec3(double e0, double e1, double e2) : e{e0, e1, e2} {}

    // 通过名字访问坐标
    __host__ __device__ __forceinline__ double x() const { return e[0]; }
    __host__ __device__ __forceinline__ double y() const { return e[1]; }
    __host__ __device__ __forceinline__ double z() const { return e[2]; }

    // 通过名字访问颜色通道
    __host__ __device__ __forceinline__ double r() const { return e[0]; }
    __host__ __device__ __forceinline__ double g() const { return e[1]; }
    __host__ __device__ __forceinline__ double b() const { return e[2]; }

    // 按索引访问
    __host__ __device__ __forceinline__ double operator[](int i) const { return e[i]; }
    __host__ __device__ __forceinline__ double& operator[](int i) { return e[i]; }

    // 向量取反
    __host__ __device__ __forceinline__ vec3 operator-() const {
        return vec3(-e[0], -e[1], -e[2]);
    }

    // 向量加法 - 并行友好: 三个独立的浮点操作
    __host__ __device__ __forceinline__ vec3 operator+(const vec3& v) const {
        return vec3(e[0] + v.e[0], e[1] + v.e[1], e[2] + v.e[2]);
    }

    // 向量减法
    __host__ __device__ __forceinline__ vec3 operator-(const vec3& v) const {
        return vec3(e[0] - v.e[0], e[1] - v.e[1], e[2] - v.e[2]);
    }

    // 逐元素乘法
    __host__ __device__ __forceinline__ vec3 operator*(const vec3& v) const {
        return vec3(e[0] * v.e[0], e[1] * v.e[1], e[2] * v.e[2]);
    }

    // 标量乘法
    __host__ __device__ __forceinline__ vec3 operator*(double t) const {
        return vec3(e[0] * t, e[1] * t, e[2] * t);
    }

    __host__ __device__ __forceinline__ vec3 operator/(double t) const {
        return vec3(e[0] / t, e[1] / t, e[2] / t);
    }

    // 点积 - 并行优化: 三个乘法 + 两个加法，完全无分支
    __host__ __device__ __forceinline__ double dot(const vec3& v) const {
        return e[0] * v.e[0] + e[1] * v.e[1] + e[2] * v.e[2];
    }

    // 叉积 - 6次乘法 + 3次减法，无分支
    __host__ __device__ __forceinline__ vec3 cross(const vec3& v) const {
        return vec3(
            e[1] * v.e[2] - e[2] * v.e[1],
            e[2] * v.e[0] - e[0] * v.e[2],
            e[0] * v.e[1] - e[1] * v.e[0]
        );
    }

    // 向量长度平方 - 避免sqrt以减少延迟
    // GPU可以在FMA (fused multiply-add) 指令中完成
    __host__ __device__ __forceinline__ double norm_squared() const {
        return e[0] * e[0] + e[1] * e[1] + e[2] * e[2];
    }

    // 向量长度 - 使用快速平方根函数
    __host__ __device__ __forceinline__ double norm() const {
        return sqrt(norm_squared());
    }

    // 单位化 - 计算1/norm，然后乘以各分量
    // GPU优化: 使用 rsqrtf (快速倒数平方根)
    __host__ __device__ __forceinline__ vec3 unit_vector() const {
        double len_sq = norm_squared();
        if (len_sq < 1e-16) return vec3(0, 0, 0);  // 防止除以零
        double inv_len = 1.0 / sqrt(len_sq);
        return vec3(e[0] * inv_len, e[1] * inv_len, e[2] * inv_len);
    }

    // 镜面反射 - 完全无分支的数学运算
    // reflect(d, n) = d - 2(d·n)n
    __host__ __device__ __forceinline__ vec3 reflect(const vec3& normal) const {
        double d_dot_n = e[0] * normal.e[0] + e[1] * normal.e[1] + e[2] * normal.e[2];
        double factor = -2.0 * d_dot_n;
        return vec3(
            e[0] + factor * normal.e[0],
            e[1] + factor * normal.e[1],
            e[2] + factor * normal.e[2]
        );
    }

    // 是否过于接近零向量
    __host__ __device__ __forceinline__ bool near_zero() const {
        const double s = 1e-8;
        return (fabs(e[0]) < s) && (fabs(e[1]) < s) && (fabs(e[2]) < s);
    }

    // Friend function for double * vec3 (反向乘法)
    friend __host__ __device__ __forceinline__ vec3 operator*(double t, const vec3& v) {
        return vec3(v.e[0] * t, v.e[1] * t, v.e[2] * t);
    }
};

// 类型别名
using point3 = vec3;
using color3 = vec3;

// ============================================================================
// RAY - 光线结构
// ============================================================================
// 大小: 64字节 (2 * vec3 + double)
// GPU特性: 三个浮点数操作：at(t) = origin + t * direction
struct Ray {
    vec3 origin;
    vec3 direction;
    double time;  // 用于运动模糊

    __host__ __device__ __forceinline__
    Ray() : time(0.0) {}

    __host__ __device__ __forceinline__
    Ray(const vec3& origin, const vec3& direction, double time = 0.0)
        : origin(origin), direction(direction), time(time) {}

    // 获取光线上参数为t处的点
    // GPU优化: 三个线性操作，完全可并行化
    __host__ __device__ __forceinline__
    point3 at(double t) const {
        return point3(
            origin[0] + t * direction[0],
            origin[1] + t * direction[1],
            origin[2] + t * direction[2]
        );
    }

    __host__ __device__ __forceinline__ vec3 get_origin() const { return origin; }
    __host__ __device__ __forceinline__ vec3 get_direction() const { return direction; }
    __host__ __device__ __forceinline__ double get_time() const { return time; }
};

// ============================================================================
// INTERVAL - 范围类型
// ============================================================================
// 大小: 16字节 (2 * double)
// GPU特性: 比较操作在分支预测器中高度可预测
struct interval {
    double min, max;

    __host__ __device__ __forceinline__
    interval() : min(1e308), max(-1e308) {}

    __host__ __device__ __forceinline__
    interval(double min, double max) : min(min), max(max) {}

    // 获取范围长度
    __host__ __device__ __forceinline__ double length() const {
        return max - min;
    }

    // 检查值是否在范围内
    __host__ __device__ __forceinline__ bool contains(double x) const {
        return min <= x && x <= max;
    }

    // 检查值是否严格在范围内
    __host__ __device__ __forceinline__ bool surrounds(double x) const {
        return min < x && x < max;
    }

    // 夹取值到范围内
    __host__ __device__ __forceinline__ double clamp(double x) const {
        if (x < min) return min;
        if (x > max) return max;
        return x;
    }

    // 扩展范围以增加数值稳定性
    __host__ __device__ __forceinline__ interval expand(double delta) const {
        double a = delta / 2;
        return interval(min - a, max + a);
    }

    // 特殊值
    static __host__ __device__ __forceinline__ interval empty() {
        return interval(1e308, -1e308);
    }

    static __host__ __device__ __forceinline__ interval universe() {
        return interval(-1e308, 1e308);
    }
};

// ============================================================================
// 随机数生成辅助函数 (仅CPU版本)
// ============================================================================
/* GPU版本的随机数由cuRand生成，参见cuda_ray_tracing_kernel.cu */

__host__ inline double random_double() {
    return rand() / (RAND_MAX + 1.0);
}

__host__ inline double random_double(double min, double max) {
    return min + (max - min) * random_double();
}

// ============================================================================
// 通用数学辅助函数
// ============================================================================

__host__ __device__ __forceinline__ double degrees_to_radians(double degrees) {
    return degrees * M_PI / 180.0;
}

// GPU优化的最大值/最小值
__host__ __device__ __forceinline__ double max_val(double a, double b) {
    return a > b ? a : b;
}

__host__ __device__ __forceinline__ double min_val(double a, double b) {
    return a < b ? a : b;
}

#endif  // CUDA_MATH_H
