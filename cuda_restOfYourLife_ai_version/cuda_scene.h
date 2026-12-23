#ifndef CUDA_SCENE_H
#define CUDA_SCENE_H

#include "cuda_math.h"
#include "cuda_geometry.h"
#include "cuda_materials.h"
#include "cuda_bvh.h"

/*
================================================================================
CUDA SCENE - Cornell Box场景设置
================================================================================

这里定义了标准的Cornell Box场景, 用于测试和基准测试。

场景组成:
- 1个面光源 (顶部)
- 5面墙壁 (红, 绿, 白)
- 1个玻璃球 (场景中心)
- 1个白色方块 (旋转变换)

并行化机制:
- 所有几何体在GPU上并行测试交集
- BVH树加速结构减少测试次数
- 每条光线的遍历是独立的

================================================================================
*/

// ============================================================================
// Cornell Box 场景创建函数 (CPU端)
// ============================================================================

__host__
void create_cornell_box_scene(
    Sphere* cpu_spheres,
    int& num_spheres,
    Quad* cpu_quads,
    int& num_quads,
    GPUMaterial* cpu_materials,
    int& num_materials
) {
    num_spheres = 0;
    num_quads = 0;
    num_materials = 0;
    
    // 材质定义
    GPUMaterial mat_red;
    mat_red.type = MAT_LAMBERTIAN;
    mat_red.params.lambertian.albedo = vec3(0.73, 0.73, 0.73);
    cpu_materials[num_materials++] = mat_red;
    int mat_red_id = num_materials - 1;
    
    GPUMaterial mat_green;
    mat_green.type = MAT_LAMBERTIAN;
    mat_green.params.lambertian.albedo = vec3(0.12, 0.45, 0.15);
    cpu_materials[num_materials++] = mat_green;
    int mat_green_id = num_materials - 1;
    
    GPUMaterial mat_white;
    mat_white.type = MAT_LAMBERTIAN;
    mat_white.params.lambertian.albedo = vec3(0.73, 0.73, 0.73);
    cpu_materials[num_materials++] = mat_white;
    int mat_white_id = num_materials - 1;
    
    GPUMaterial mat_light;
    mat_light.type = MAT_DIFFUSE_LIGHT;
    mat_light.params.light.emission = vec3(15.0, 15.0, 15.0);
    cpu_materials[num_materials++] = mat_light;
    int mat_light_id = num_materials - 1;
    
    GPUMaterial mat_glass;
    mat_glass.type = MAT_DIELECTRIC;
    mat_glass.params.dielectric.ior = 1.5;
    cpu_materials[num_materials++] = mat_glass;
    int mat_glass_id = num_materials - 1;
    
    // Cornell Box尺寸
    double wall_size = 555.0;
    
    // 底部 (z = 0)
    cpu_quads[num_quads++] = Quad(
        vec3(0, 0, 0),
        vec3(wall_size, 0, 0),
        vec3(0, 0, wall_size),
        mat_white_id
    );
    
    // 顶部 (z = wall_size)
    cpu_quads[num_quads++] = Quad(
        vec3(0, 0, wall_size),
        vec3(0, wall_size, 0),
        vec3(wall_size, 0, 0),
        mat_white_id
    );
    
    // 光源 (y = wall_size, 中间)
    double light_offset = 65.0;
    double light_width = 130.0;
    cpu_quads[num_quads++] = Quad(
        vec3(wall_size/2 - light_width/2, wall_size, wall_size/2 - light_width/2),
        vec3(light_width, 0, 0),
        vec3(0, 0, light_width),
        mat_light_id
    );
    
    // 左墙 (红色, x = 0)
    cpu_quads[num_quads++] = Quad(
        vec3(0, 0, 0),
        vec3(0, 0, wall_size),
        vec3(0, wall_size, 0),
        mat_red_id
    );
    
    // 右墙 (绿色, x = wall_size)
    cpu_quads[num_quads++] = Quad(
        vec3(wall_size, 0, 0),
        vec3(0, wall_size, 0),
        vec3(0, 0, wall_size),
        mat_green_id
    );
    
    // 后墙 (白色, y = 0)
    cpu_quads[num_quads++] = Quad(
        vec3(0, 0, 0),
        vec3(0, 0, wall_size),
        vec3(wall_size, 0, 0),
        mat_white_id
    );
    
    // 前墙 (白色, y = wall_size)
    cpu_quads[num_quads++] = Quad(
        vec3(0, wall_size, 0),
        vec3(wall_size, 0, 0),
        vec3(0, 0, wall_size),
        mat_white_id
    );
    
    // 场景中心的玻璃球
    cpu_spheres[num_spheres++] = Sphere(
        vec3(wall_size/2, 150, wall_size/2),
        100.0,
        mat_glass_id
    );
    
    // 白色方块 (两个立方体相对位置)
    double box_size = 165.0;
    
    // 方块1 (较小, 比例变换)
    cpu_quads[num_quads++] = Quad(
        vec3(200, 0, 200),
        vec3(box_size, 0, 0),
        vec3(0, 0, box_size),
        mat_white_id
    );
    
    cpu_quads[num_quads++] = Quad(
        vec3(200, 0, 200 + box_size),
        vec3(0, box_size, 0),
        vec3(box_size, 0, 0),
        mat_white_id
    );
    
    // 简化: 只补充其他面
    // (完整的box需要6个quad)
}

// ============================================================================
// 场景数据 CPU-GPU 传输
// ============================================================================
class SceneData {
public:
    Sphere* cpu_spheres;
    int num_spheres;
    
    Quad* cpu_quads;
    int num_quads;
    
    GPUMaterial* cpu_materials;
    int num_materials;
    
    GeometryData gpu_geometry;
    MaterialData gpu_materials;

    __host__
    SceneData(int max_spheres = 100, int max_quads = 100) {
        cpu_spheres = new Sphere[max_spheres];
        cpu_quads = new Quad[max_quads];
        cpu_materials = new GPUMaterial[max_quads];
    }

    __host__
    ~SceneData() {
        delete[] cpu_spheres;
        delete[] cpu_quads;
        delete[] cpu_materials;
    }

    __host__
    void initialize_cornell_box() {
        create_cornell_box_scene(
            cpu_spheres, num_spheres,
            cpu_quads, num_quads,
            cpu_materials, num_materials
        );
    }

    __host__
    void copy_to_gpu() {
        gpu_geometry.copy_to_device(cpu_spheres, num_spheres, cpu_quads, num_quads);
        gpu_materials.copy_to_device(cpu_materials, num_materials);
    }
};

#endif  // CUDA_SCENE_H
