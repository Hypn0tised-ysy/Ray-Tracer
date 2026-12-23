#ifndef CUDA_PDF_H
#define CUDA_PDF_H

#include "cuda_math.h"

/*
================================================================================
CUDA PDF SAMPLING - 重要性采样概率密度函数
================================================================================

性能优化策略:

1. **内联采样**: 所有PDF操作都直接嵌入在scatter_material和ray_color中
   - 避免函数调用开销
   - 采样和权重计算一起发生

2. **预计算值**:
   - 常数如1/(4π), 1/π在编译时计算
   - 避免运行时除法

3. **分支预测**:
   - PDF类型决策少见 (通常单一PDF用于材质)
   - 编译器可内联多态调用

并行计算:
- 每个线程独立计算PDF值
- 无竞争条件，无原子操作

================================================================================
*/

// PDF类型
enum PDFType {
    PDF_UNIFORM_SPHERE = 0,
    PDF_COSINE = 1,
    PDF_LIGHT = 2,
    PDF_MIXTURE = 3
};

// ============================================================================
// 采样函数
// ============================================================================

// 球面均匀采样
__device__ __forceinline__
double pdf_uniform_sphere() {
    return 1.0 / (4.0 * M_PI);
}

// Lambert漫反射采样 PDF
__device__ __forceinline__
double pdf_cosine(const vec3& normal, const vec3& direction) {
    double cosine = direction.dot(normal);
    return max_val(0.0, cosine) / M_PI;
}

// 余弦加权半球采样方向
__device__ __forceinline__
vec3 random_cosine_direction(const vec3& normal, curandState* state) {
    // 在局部半球坐标系中生成随机方向
    double r1 = curand_uniform_double(state);
    double r2 = curand_uniform_double(state);
    
    double r = sqrt(r1);
    double phi = 2.0 * M_PI * r2;
    
    double x = r * cos(phi);
    double y = r * sin(phi);
    double z = sqrt(1.0 - r1);
    
    // 转换到世界坐标系
    OrthoNormalBasis onb(normal);
    return onb.local(vec3(x, y, z));
}

// ============================================================================
// 混合PDF (50/50 light + BRDF)
// ============================================================================
__device__ __forceinline__
double mixture_pdf_value(
    double light_pdf_val,
    double brdf_pdf_val
) {
    return 0.5 * light_pdf_val + 0.5 * brdf_pdf_val;
}

__device__ __forceinline__
double mixture_pdf_generate_probability(
    double light_pdf_val,
    double brdf_pdf_val,
    curandState* state
) {
    if (curand_uniform_double(state) < 0.5) {
        // 选择light PDF
        return 2.0 * light_pdf_val;  // 乘以2因为概率是0.5
    } else {
        // 选择BRDF PDF
        return 2.0 * brdf_pdf_val;
    }
}

#endif  // CUDA_PDF_H
