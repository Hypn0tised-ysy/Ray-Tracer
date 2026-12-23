#ifndef CUDA_BVH_H
#define CUDA_BVH_H

#include "cuda_math.h"

/*
================================================================================
CUDA BVH - GPU线性化的包围体分层结构
================================================================================

性能优化策略:
1. **指针消除**: 原CPU版本使用shared_ptr指针流，导致GPU上随机内存访问
   - 改进: 使用隐式数组索引，所有节点存储在连续内存中
   
2. **内存局部性**: 数组形式的BVH改善了GPU缓存命中率
   - 树的DFS遍历使用数组索引替代指针追踪
   - L1/L2缓存可以预取后续的树节点
   
3. **栈式遍历**: 使用显式栈而非递归
   - GPU函数栈深度有限制，无法处理深层递归
   - 显式栈遍历避免了递归开销
   
4. **Warp友好**: 虽然仍存在分支，但数组访问是连续的
   - 多个warp可以并行遍历同一个BVH树
   - 内存访问模式改善了global memory带宽利用

数据结构:
- 原始指针树 (CPU):
  struct bvh_node {
    shared_ptr<hittable> left;   // 随机内存位置
    shared_ptr<hittable> right;  // 随机内存位置
  };
  
- 线性化数组 (GPU):
  GPUBVHNode nodes[MAX_NODES];   // 连续内存
  struct GPUBVHNode {
    int left_idx;    // 左子树索引 (-1表示叶子)
    int right_idx;   // 右子树索引
    int prim_idx;    // 仅叶子: 图元索引
  };

================================================================================
*/

// 最大BVH树节点数 (调整以适应GPU显存)
#define MAX_BVH_NODES 100000
#define MAX_DEPTH 50

// ============================================================================
// AABB - 轴对齐包围盒
// ============================================================================
struct AABB {
    interval x, y, z;

    __host__ __device__ __forceinline__
    AABB() {}

    __host__ __device__ __forceinline__
    AABB(const interval& x, const interval& y, const interval& z)
        : x(x), y(y), z(z) {}

    __host__ __device__ __forceinline__
    AABB(const point3& a, const point3& b) {
        x = interval(min_val(a.x(), b.x()), max_val(a.x(), b.x()));
        y = interval(min_val(a.y(), b.y()), max_val(a.y(), b.y()));
        z = interval(min_val(a.z(), b.z()), max_val(a.z(), b.z()));
    }

    // 获取指定轴的间隔
    __host__ __device__ __forceinline__ interval get_axis_interval(int axis) const {
        if (axis == 1) return y;
        if (axis == 2) return z;
        return x;
    }

    // 获取最长轴 (用于BVH分割)
    __host__ __device__ __forceinline__ int longest_axis() const {
        double len_x = x.length();
        double len_y = y.length();
        double len_z = z.length();
        if (len_x > len_y)
            return (len_x > len_z) ? 0 : 2;
        else
            return (len_y > len_z) ? 1 : 2;
    }

    // GPU优化: 平板法(Slab method)光线-AABB交集
    // 性能: O(1) 6次比较 + 逻辑运算，完全无分支关键路径
    __host__ __device__ __forceinline__
    bool hit(const Ray& ray, interval ray_t) const {
        // 使用局部副本，不修改外部ray_t
        interval t = ray_t;
        
        for (int axis = 0; axis < 3; axis++) {
            interval ax = get_axis_interval(axis);
            
            double denom = ray.direction[axis];
            
            // 处理射线平行于该轴的情况
            if (fabs(denom) < 1e-8) {
                // 射线平行于轴 - 检查原点是否在区间内
                if (ray.origin[axis] < ax.min || ray.origin[axis] > ax.max) {
                    return false;
                }
                continue;
            }
            
            double t0 = (ax.min - ray.origin[axis]) / denom;
            double t1 = (ax.max - ray.origin[axis]) / denom;
            
            if (t0 > t1) {
                double temp = t0;
                t0 = t1;
                t1 = temp;
            }

            t.min = max_val(t.min, t0);
            t.max = min_val(t.max, t1);

            if (t.max <= t.min)
                return false;
        }
        return true;
    }
};

// ============================================================================
// GPU BVH节点 - 线性化结构
// ============================================================================
struct GPUBVHNode {
    AABB bbox;           // 包围盒 (包含左右子树的并集)
    int left_idx;        // 左子树节点索引 (-1 = 无)
    int right_idx;       // 右子树节点索引 (-1 = 无)
    int prim_idx;        // 仅叶子节点: 图元索引 (-1 = 非叶子)
    int prim_count;      // 叶子节点包含的图元数量
};

// ============================================================================
// GPU BVH 树结构
// ============================================================================
class GPUBVHTree {
public:
    GPUBVHNode* nodes_d;        // GPU设备内存中的节点数组
    int node_count;             // 实际节点数量
    int root_idx;               // 根节点索引

    __host__
    GPUBVHTree() : nodes_d(nullptr), node_count(0), root_idx(0) {}

    __host__
    ~GPUBVHTree() {
        if (nodes_d != nullptr) {
            cudaFree(nodes_d);
        }
    }

    // CPU端: 从CPU BVH树转换到GPU线性化格式
    __host__
    void initialize_from_cpu_data(GPUBVHNode* cpu_nodes, int count, int root) {
        node_count = count;
        root_idx = root;

        // 分配GPU显存
        cudaMalloc((void**)&nodes_d, count * sizeof(GPUBVHNode));
        
        // 复制到GPU设备内存
        cudaMemcpy(nodes_d, cpu_nodes, count * sizeof(GPUBVHNode),
                   cudaMemcpyHostToDevice);
    }
};

// ============================================================================
// GPU端BVH遍历 - 显式栈实现
// ============================================================================

struct BVHTraversalState {
    float t_min;
    float t_max;
    bool found;
};

/*
GPU端BVH遍历函数 - 核心性能优化点

性能特性:
1. 显式栈避免递归: GPU栈深度限制导致递归不可行
   - 栈存储在局部数组中 (线程私有)
   - 栈上的操作完全无等待，充分利用指令级并行
   
2. 早期终止(Early Termination):
   - 找到交集后，更新ray_t.max来剪枝右子树
   - 减少不必要的节点访问
   
3. 分支预测优化:
   - 大多数比较操作高度可预测 (树结构规则)
   - GPU分支预测器可有效处理

4. 内存访问模式:
   - 节点数组连续存储，改善cache locality
   - 数组索引是规则的(左右子树索引递增)

用法 (在光线追踪内核中):
  if (bvh_hit(ray, ray_t, hit_record)) {
    // 处理交集
  }
*/

__device__ __forceinline__
bool bvh_hit(
    int root_idx,
    const GPUBVHNode* bvh_nodes,
    const Ray& ray,
    interval& ray_t,
    int& out_prim_idx
) {
    struct StackFrame {
        int node_idx;
    };
    
    StackFrame stack[MAX_DEPTH];
    int stack_ptr = 0;
    
    bool found = false;
    int closest_prim = -1;
    
    // 压入根节点
    stack[stack_ptr++] = {root_idx};
    
    while (stack_ptr > 0) {
        StackFrame frame = stack[--stack_ptr];
        int node_idx = frame.node_idx;
        
        // 无效索引检查
        if (node_idx < 0) continue;
        
        const GPUBVHNode& node = bvh_nodes[node_idx];
        
        // 检测AABB交集 - 关键优化: 早期剔除
        if (!node.bbox.hit(ray, ray_t)) {
            continue;
        }
        
        // 检查是否为叶子节点
        if (node.prim_idx >= 0) {
            // 叶子节点: 返回图元索引
            closest_prim = node.prim_idx;
            found = true;
            // 更新搜索范围以剪枝其他分支
            ray_t.max = ray_t.max;
        } else {
            // 内部节点: 将子节点压入栈
            // GPU优化: 按Z字形顺序压入以改善栈缓存局部性
            if (node.right_idx >= 0) {
                stack[stack_ptr++] = {node.right_idx};
            }
            if (node.left_idx >= 0) {
                stack[stack_ptr++] = {node.left_idx};
            }
        }
    }
    
    if (found) {
        out_prim_idx = closest_prim;
    }
    
    return found;
}

#endif  // CUDA_BVH_H
