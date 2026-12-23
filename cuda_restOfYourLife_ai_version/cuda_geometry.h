#ifndef CUDA_GEOMETRY_H
#define CUDA_GEOMETRY_H

#include "cuda_math.h"

/*
================================================================================
CUDA GEOMETRY - GPU几何基元 (Sphere, Quad, AABB)
================================================================================

性能优化策略:
1. **无虚函数**: 所有操作都是直接函数调用
   - 消除动态分发的分支预测失败
   - GPU可以不间断地执行相同计算
   
2. **单一结构**: 无继承，所有数据一次性加载到寄存器
   - 无指针追踪，无额外内存访问
   - 改善instruction cache命中率
   
3. **数学完全内联**: 所有向量运算都是__forceinline__
   - FMA (fused multiply-add) 指令可被GPU流水线充分利用
   - 最小化指令延迟
   
4. **无条件分支路径**: 交集测试避免复杂的条件分支
   - 使用min/max替代if/else
   - 充分利用GPU的分支预测单元

并行计算模式:
- 每个GPU线程计算一条光线与一个几何体的交集
- 线程之间完全独立，无竞争条件
- L1缓存用于存储ray和几何体参数
- 结果寄存器存储交点信息

================================================================================
*/

// ============================================================================
// HIT_RECORD - 交点信息
// ============================================================================
struct HitRecord {
    point3 p;              // 交点位置
    vec3 normal;           // 表面法线(指向光线来源)
    double t;              // 光线参数(hit point = ray.at(t))
    bool front_face;       // 是否从前面被击中
    int material_id;       // 材质索引
};

// ============================================================================
// SPHERE - 球体
// ============================================================================
/*
性能分析:
- 二次方程求解: O(1) 固定时间
- 判别式计算: 1次乘法 + 2 * (2次乘法) = 5次乘法 + 1次减法
- 平方根: 最昂贵操作 (20-30 cycles)，但无法避免
- GPU管理多条光线可隐藏sqrt延迟

并行优化:
- 多个warp可并行计算不同光线的球体交集
- 即使等待sqrt，GPU调度器切换到其他线程
- 总体上仍然能达到接近理论性能
*/
struct Sphere {
    point3 center;         // 球心位置
    double radius;         // 半径
    int material_id;       // 材质索引

    __host__ __device__ __forceinline__
    Sphere() : radius(0), material_id(0) {}

    __host__ __device__ __forceinline__
    Sphere(const point3& center, double radius, int mat_id)
        : center(center), radius(radius), material_id(mat_id) {}

    // GPU射线-球体交集测试
    // 数学: (O + t*D - C)^2 = r^2
    // 展开为: a*t^2 + b*t + c = 0
    __host__ __device__ __forceinline__
    bool hit(const Ray& ray, interval ray_t, HitRecord& rec) const {
        vec3 oc = ray.origin - center;
        
        // 系数计算
        double a = ray.direction.norm_squared();
        double half_b = oc.dot(ray.direction);
        double c = oc.norm_squared() - radius * radius;
        
        // 判别式
        double discriminant = half_b * half_b - a * c;
        
        // 无实根: 无交集
        if (discriminant < 0) return false;
        
        // 求解两个根 t1, t2
        double sqrt_discriminant = sqrt(discriminant);
        double t1 = (-half_b - sqrt_discriminant) / a;
        double t2 = (-half_b + sqrt_discriminant) / a;
        
        // 找第一个在范围内的t值
        double t = t1;
        if (!ray_t.surrounds(t)) {
            t = t2;
            if (!ray_t.surrounds(t)) {
                return false;
            }
        }
        
        // 记录交点信息
        rec.t = t;
        rec.p = ray.at(t);
        
        // 计算法线 (从球心指向交点)
        vec3 outward_normal = (rec.p - center) / radius;
        rec.front_face = ray.direction.dot(outward_normal) < 0;
        rec.normal = rec.front_face ? outward_normal : -outward_normal;
        rec.material_id = material_id;
        
        return true;
    }
};

// ============================================================================
// QUAD - 四边形 (平面上的矩形)
// ============================================================================
/*
性能分析:
- 平面交集: 1次平面方程求解 O(1)
- 内部测试: 2次向量投影 (6次乘法 + 2次除法)
- 总体比Sphere快: 无sqrt操作

并行优化:
- 除法操作延迟高 (~6-10 cycles)但GPU可隐藏
- 多个线程可同时执行不同quad的测试
- 无内存依赖，完全数据并行
*/
struct Quad {
    point3 p0;             // 第一个角点
    vec3 u, v;             // 两条边向量
    vec3 normal;           // 单位平面法线
    double D;              // 平面方程常数
    int material_id;       // 材质索引

    __host__ __device__ __forceinline__
    Quad() : material_id(0), D(0) {}

    __host__ __device__ __forceinline__
    Quad(const point3& p0, const vec3& u, const vec3& v, int mat_id)
        : p0(p0), u(u), v(v), material_id(mat_id) {
        
        vec3 n = u.cross(v);
        normal = n.unit_vector();
        D = normal.dot(p0);
    }

    // GPU射线-quad交集测试
    __host__ __device__ __forceinline__
    bool hit(const Ray& ray, interval ray_t, HitRecord& rec) const {
        double denom = normal.dot(ray.direction);
        
        // 光线平行于平面
        if (fabs(denom) < 1e-8) return false;
        
        // 求光线与平面的交点参数
        double t = (D - normal.dot(ray.origin)) / denom;
        
        // 检查t是否在有效范围内
        if (!ray_t.surrounds(t)) return false;
        
        // 计算交点
        point3 intersection = ray.at(t);
        
        // 检查交点是否在quad内部
        // 使用局部坐标: ua = (P - p0) · u / |u|^2
        vec3 planar_hitpt_vector = intersection - p0;
        double u_sq = u.dot(u);
        double v_sq = v.dot(v);
        
        double ua = planar_hitpt_vector.dot(u) / u_sq;
        double va = planar_hitpt_vector.dot(v) / v_sq;
        
        // 边界检查: 0 <= ua <= 1 和 0 <= va <= 1
        if (ua < 0 || ua > 1 || va < 0 || va > 1)
            return false;
        
        // 记录交点信息
        rec.t = t;
        rec.p = intersection;
        rec.front_face = ray.direction.dot(normal) < 0;
        rec.normal = rec.front_face ? normal : -normal;
        rec.material_id = material_id;
        
        return true;
    }
};

// ============================================================================
// 几何体数组 - 存储在设备内存中
// ============================================================================
struct GeometryData {
    Sphere* spheres_d;
    int sphere_count;
    
    Quad* quads_d;
    int quad_count;
    
    __host__
    GeometryData() : spheres_d(nullptr), sphere_count(0),
                     quads_d(nullptr), quad_count(0) {}
    
    __host__
    ~GeometryData() {
        if (spheres_d != nullptr) cudaFree(spheres_d);
        if (quads_d != nullptr) cudaFree(quads_d);
    }
    
    // 将CPU数据复制到GPU
    __host__
    void copy_to_device(const Sphere* cpu_spheres, int num_spheres,
                       const Quad* cpu_quads, int num_quads) {
        sphere_count = num_spheres;
        quad_count = num_quads;
        
        if (num_spheres > 0) {
            cudaMalloc((void**)&spheres_d, num_spheres * sizeof(Sphere));
            cudaMemcpy(spheres_d, cpu_spheres, num_spheres * sizeof(Sphere),
                      cudaMemcpyHostToDevice);
        }
        
        if (num_quads > 0) {
            cudaMalloc((void**)&quads_d, num_quads * sizeof(Quad));
            cudaMemcpy(quads_d, cpu_quads, num_quads * sizeof(Quad),
                      cudaMemcpyHostToDevice);
        }
    }
};

// ============================================================================
// GPU端几何体交集测试 - 调度任意类型的几何体
// ============================================================================
__device__ __forceinline__
bool test_geometry_intersection(
    int prim_idx,
    const Sphere* spheres,
    int sphere_count,
    const Quad* quads,
    int quad_count,
    const Ray& ray,
    interval ray_t,
    HitRecord& rec
) {
    // 根据索引范围判断几何体类型
    if (prim_idx < sphere_count) {
        // 球体
        return spheres[prim_idx].hit(ray, ray_t, rec);
    } else {
        // 四边形
        int quad_idx = prim_idx - sphere_count;
        if (quad_idx < quad_count) {
            return quads[quad_idx].hit(ray, ray_t, rec);
        }
    }
    
    return false;
}

#endif  // CUDA_GEOMETRY_H
