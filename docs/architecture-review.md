# myRayTracer 架构评审：从表面路径追踪到 Disney Cloud

**Task 01 · 2026-12-23 · Linux / WSL2 · 基线 `main@79efd8d`**

范围：源码评审、构建与小场景验证、后续设计。本文保留 Task 01 的基线和证据。评审时尚未实施 M0；第 6.1 节是建议的数学契约，第 7.3 节是接口草案，不是旧版行为或已定接口。

**后续接手**：[协作与构建入口](../AGENTS.md) · [当前进度与验收](progress.md) · [已定决策和候选方案](decisions.md) · [现有数学约定](math-conventions.md)

**2027-01-02 · M4 设计已确认**：[第 9 节](#9-m4-均匀参与介质)是当前设计；首个实施单元见 [M4.1](#m41-介质模型与解析透射率)。下方第 1–8 节保留 Task 01 评审历史，不重复初始化。

## 评审结论

**给 DeepSeek 的起步要求：先从 `main` 新建并切换到 `volumn-cloud-rendering` 分支，再把 [src/restOfYourLife/](../src/restOfYourLife/) 的全部内容原样复制到仓库根目录下新建的 `volumn-cloud-renderer/`。** 后续渲染器实现和重构都在新目录内进行，原第三册作为只读的 Cornell Box 回归基线。具体命令见[第 7.4 节](#74-deepseek-实现指引m0)。

不要把 `constant_medium` 直接扩写为云渲染器。目前最值得保留的是相机投影、几何求交、纹理和方向采样；最需要分开的，是确定性的“前方有什么表面”与随机的“到达它之前是否发生体散射”。

| 决策依据 | 本次证据 | 对开发的影响 |
|---|---|---|
| 表面渲染可以作为起点 | 根工程四个目标均构建成功；第三册 64² Cornell Box 两次逐字节相同 | 不重写数学库和几何层；先固定回归输入 |
| 两套体积路径都不能直接当参考答案 | 第二册散射起点错误；第三册实际构造介质时链接失败 | 历史烟雾图只能作运行样例，不能作物理真值 |
| 求交与介质采样的耦合会改变物理结果 | 同一介质直接查碰撞率 0.631555，单叶 BVH 下为 0.863925 | 介质边界可加速，随机自由程不应由 BVH 叶子抽取 |
| 不能直接把相机拆成若干 `.cpp` | 两个翻译单元同时包含 `camera.h`，链接器报告 76 条重复定义 | 先隔离 CPU 构建和单一定义，再拆 Film 与 Integrator |
| 官方场景需要的远不止读文件 | 太阳为 Delta Direction，天空为 Uniform Infinite；介质定义和边界变换不同 | 在 NanoVDB 前完成光源、阴影透射率、空间约定和解析测试 |

**建议的第一个任务：建立可独立构建、可回归的 CPU 基线**（见第 7 节）。第一步不改估计量、不换 RNG、不同时迁移 CUDA。后续实现者可以按第 8 节逐阶段交付。

**阅读导航**：[工程清单](#1-工程边界与能力清单) · [验证记录](#2-构建与验证记录) · [调用关系](#3-从-main-追到一个像素) · [介质审查](#4-介质专项审查) · [问题清单](#5-质量清单与优先级) · [官方场景与数学约定](#6-从官方场景反推最小需求) · [目标架构](#7-渐进式目标架构与第一个任务) · [里程碑](#8-开发里程碑与验收)

## 1. 工程边界与能力清单

### 1.1 目录与构建

根工程由 [CMakeLists.txt](../CMakeLists.txt#L3) 决定。Git 跟踪的 `src/` 下有 74 个文件；三册是独立源码快照，不是顺次链接的三个库。按内容比较相同文件，逐项核对差异与入口；第三方 `stb_image` 按加载、转换、释放和编译边界审查，不评估各格式解码器内部算法。

| 路径 | 实际角色 |
|---|---|
| [src/inOneWeekend/](../src/inOneWeekend/) | 11 个文件。`main → initialize_world_object / initialize_camera → Camera::render`；随机静态球群、天空渐变、随机像素抖动、薄透镜，1200 宽、500 spp、深度 50。 |
| [src/nextWeek/](../src/nextWeek/main.cpp#L593) | 19 个文件。命令行必须给一个场景号：1 运动球、2 棋盘球、3 地球、4 Perlin、5 Quad、6 发光球与面、7 Cornell Box、8 Cornell Smoke、9 综合场景。已有分层采样、运动模糊、BVH、纹理、发光和介质；无第三册的显式方向 PDF 组合。 |
| [src/restOfYourLife/](../src/restOfYourLife/main.cpp#L29) | 21 个文件。固定 Cornell Box；加入 `onb`、`pdf` 家族及 `scatter_record`。`argc/argv` 未使用。默认场景不实例化介质，不构建 BVH。 |
| [src/cuda_restOfYourLife/](../src/cuda_restOfYourLife/main.cu#L62) | 22 个跟踪文件。第四个目标；独立主机类副本和 [CUDA bridge](../src/cuda_restOfYourLife/cuda_renderer_bridge.cuh#L255)。不是前三个目标的公共并行后端。 |
| [src/external/](../src/external/stb_image.h)、[images/](../images/) | 自带 `stb_image` v2.30；地球贴图在 [images/texture/](../images/texture/)，各册目录存历史 PPM、PNG。PNG 样图不代表程序有 PNG 编码器。未找到本地 `.nvdb`、`.vdb` 或 `.pbrt` 数据。 |
| [build.sh](../script/build/build.sh)、[run.sh](../script/run/run.sh#L57)、[README.md](../README.md) | 构建、重定向与历史说明。`build.sh` 会删除原 `build/`，也不转交传入的 `-j`；本次没有执行它。`build/`、`out/`、缓存、现有图像和日志都不是本次基线的输入。 |
| 工作区另有 `cuda_myRayTracer_codex_version/`、`cuda_restOfYourLife_ai_version/` | 未跟踪的独立实验，根 CMake 没有纳入。前者的第二、三册和外部头与主树相同，另有 `HostSceneBuilder → DeviceScene → render_kernel` 的 float 版本及可选 CUDA 配置。后者是另一套 `GPUCamera / SceneData / GPUBVHTree`；不能把它的功能算到根工程。 |

- **标准和依赖**：CPU 目标 C++11、关闭 CMake 语言扩展；使用标准库和自带图像头。CUDA C++17、separable compilation、CUDA Runtime 和 `curand_kernel.h`。没有 PBRT、NanoVDB、OpenVDB、OpenEXR 或 CPU 并行框架依赖。根 `project(... LANGUAGES CXX CUDA)` 在配置时就要求 CUDA 编译器；只选 CPU 目标也绕不过配置。最低版本声明 3.1 不代表支持该版本的 CUDA 构建。
- **构建细节**：每个目标目前只有一个入口翻译单元，其他实现几乎都在头文件。根配置手写 `sm_89`，本次生成的 NVCC 命令还附有 CMake 的 `compute_52/sm_52`，不宜依靠两套架构参数。GNU 警告选项放在创建目标之后，本次 CPU 编译命令中未出现。工作区的 `CMakePresets.json` 被忽略，指向 Ninja、Debug 和绝对 NVCC 路径，不是可移植的构建前提。
- **并行性**：三个 CPU 入口都是串行扫描线。CUDA 版 [Camera::render](../src/cuda_restOfYourLife/camera.h#L52) 尝试设备渲染，失败可走串行副本；但 [main.cu](../src/cuda_restOfYourLife/main.cu#L39) 在进入相机前先检查设备，无设备时会提前退出。不能据此声称支持 CPU 多线程或无卡自动回退。
- **设备路径**：`SceneConverter` 展平列表、平移、Y 旋转、球和四边形；只转换纯色和棋盘。`DevicePrimitive / DeviceMaterial / DeviceTexture / DeviceLightPrimitive` 是扁平数组，`DeviceCameraParams` 保存相机；[hit_world](../src/cuda_restOfYourLife/cuda_renderer_bridge.cuh#L795) 线性遍历，[trace_ray](../src/cuda_restOfYourLife/cuda_renderer_bridge.cuh#L1196) 迭代维护 throughput 和 radiance。每像素一个线程、16×16 线程块、cuRAND 种子 `1337 + index`，像素内仍串行采样。存在 `MAT_ISOTROPIC` 不等于可以转换 `constant_medium`；[flatten_world](../src/cuda_restOfYourLife/cuda_renderer_bridge.cuh#L496) 不接受介质或 BVH。本次未测 GPU 运行时间，不引用历史加速比作为实验数据。

### 1.2 核心类、函数和职责

下表及未特别注明的源码定位均指第三册。第一、二册同名类的行为差异另列，不视为继承关系。

| 文件 | 类型 / 入口 | 当前职责与边界 |
|---|---|---|
| [common.h](../src/restOfYourLife/common.h#L12)、[vec3.h](../src/restOfYourLife/vec3.h#L12)、[color.h](../src/restOfYourLife/color.h#L11) | `vec3`、`point3`、`color3`、`random_double/int`、`write_color` | double 向量及别名；向量乘向量是点积，RGB 分量乘用 `cwiseProduct`。反射、折射、随机方向和全局随机源混在数学层。 |
| [ray.h](../src/restOfYourLife/ray.h#L6)、[interval.h](../src/restOfYourLife/interval.h#L7)、[moving_center.h](../src/restOfYourLife/moving_center.h#L10) | `Ray`、`interval`、`moving_center` | 起点、任意长度方向、快门时间、`at(t)`；开/闭区间与裁剪；两端点线性运动。第一册射线无时间。 |
| [camera.h](../src/restOfYourLife/camera.h#L31) | `Camera` | 配置、透视投影、镜头、采样、扫描线、递归积分、背景、进度和输出调度。没有独立的 Film、Scene、Integrator、Sampler。 |
| [hittable.h](../src/restOfYourLife/hittable.h#L13) | `hit_record`、`hittable`、`translate`、`rotate_y` | 交点、正反面、迎向射线的法线、材质和 UV；几何接口还负责可选方向采样；变换包装器逆变换射线、还原交点和法线。 |
| [sphere.h](../src/restOfYourLife/sphere.h#L18)、[quad.h](../src/restOfYourLife/quad.h#L13) | `sphere`、`quad`、`box()` | 运动/静态球二次求根、球面 UV；平行四边形平面求交及局部坐标；盒子是六个 Quad 的列表。球和 Quad 均有方向采样。无通用网格、圆盘或仿射实例。 |
| [hittable_list.h](../src/restOfYourLife/hittable_list.h#L18)、[aabb.h](../src/restOfYourLife/aabb.h#L8)、[bvh.h](../src/restOfYourLife/bvh.h#L13) | `hittable_list`、`aabb`、`bvh_node` | 线性最近交点、列表等概率采样；slab 包围盒测试；最长轴按包围盒下界排序、中位二分，先左后右并收紧上限。 |
| [material.h](../src/restOfYourLife/material.h#L16) | `Material`、`scatter_record`、`lambertian`、`metal`、`dielectric`、`diffuse_light`、`isotropic` | 发光、散射、方向因子；漫反射、带 fuzz 的反射、Schlick 反射/折射与 TIR、面发光、各向同性体散射。`scatter_record` 在 PDF 与指定射线两条路径间切换。 |
| [pdf.h](../src/restOfYourLife/pdf.h#L11)、[orthonormalbasis.h](../src/restOfYourLife/orthonormalbasis.h#L7) | `pdf`、`sphere_pdf`、`cosine_pdf`、`hittable_pdf`、`mixture_pdf`、`onb` | `generate/value` 配对；全球均匀、余弦半球、几何方向、各半混合；局部方向转世界方向。`sphere_pdf` 与采样球形灯的 `sphere::pdf_value` 是两件事。 |
| [texture.h](../src/restOfYourLife/texture.h#L11)、[perlin.h](../src/restOfYourLife/perlin.h#L7)、[rtw_image.h](../src/restOfYourLife/rtw_image.h#L17) | `texture_coordinate`、`texture`、`solid_color`、`checker_texture`、`image_texture`、`perlin_noise_texture`、`perlin`、`rtw_image` | UV/位置、纯色、三维棋盘、翻转 V 后最近点图像查询、梯度噪声与 turbulence、大理石纹、图像内存和搜索路径。`perlin::trilinear_interpolation` 实为平滑梯度噪声，不是标量密度三线性插值。 |
| [constant_medium.h](../src/restOfYourLife/constant_medium.h#L14) | `constant_medium : hittable` | 包装边界，把随机体事件伪装成带 `isotropic` 材质的命中；无独立相函数、系数字段或透射率 API。 |

**光源范围**：第一册为天空渐变；第二册常量背景和双面发光材质，场景 6 同时使用球和 Quad；第三册递归调用带 `frontFace` 的单面发光重载，使用常量背景及几何采样代理。尚无独立 Light、可采样天空或方向光。第三册保留的 `background_color` 不在当前 miss 路径上。

## 2. 构建与验证记录

### 2.1 原项目和降配测试

环境为 WSL2、CMake 4.3.2、GNU C++ 11.4.0、NVCC 12.6.85。使用独立临时目录，未覆盖仓库内的任何已有输出。以下命令从仓库根执行：

```bash
D=$(mktemp -d)
cmake -S . -B "$D/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build "$D/build" --parallel 3
ctest --test-dir "$D/build" -N
"$D/build/nextWeek" 5 > "$D/quad.ppm" 2> "$D/quad.log"
```

**原工程四个目标全部链接成功；CTest 注册数为 0**，不能说“单元测试全部通过”。GCC/NVCC 均报告 `aabb.h:40` 返回临时对象引用，NVCC 另报第三方头中若干变量赋值后未使用。没有运行默认 600² 大图或 CUDA 内核。

第二、三册没有分辨率与 spp 运行时开关。以下只在标准输入中替换入口的三个参数，再用原头文件编译；没有编辑磁盘源码。第二册仅执行场景 8，第三册执行固定场景。

```bash
for target in restOfYourLife nextWeek; do
  sed -E 's/camera.image_width = 600;/camera.image_width = 64;/;s/camera.sample_per_pixel = (1000|200);/camera.sample_per_pixel = 4;/;s/camera.max_depth = 50;/camera.max_depth = 8;/' \
    "src/$target/main.cpp" |
    g++ -std=c++11 -O3 -DNDEBUG -Isrc -I"src/$target" -x c++ - -o "$D/$target"
done
"$D/restOfYourLife" > "$D/box.ppm"   2> "$D/box.log"
"$D/restOfYourLife" > "$D/again.ppm" 2> "$D/again.log"
"$D/nextWeek" 8     > "$D/smoke.ppm" 2> "$D/smoke.log"
cmp "$D/box.ppm" "$D/again.ppm"
```

| 输入 | 实际配置 | 检查结果 |
|---|---|---|
| 原 CMake `nextWeek 5` | 400×400，100 spp，深度 50 | P3，480,000 个通道值，范围 0–255 |
| 降配第三册 Cornell Box | 64×64，4 spp，深度 8 | P3，4,096 像素，3,458 个非黑；两次 SHA-256 一致 |
| 降配第二册 Cornell Smoke | 64×64，4 spp，深度 8 | P3，4,096 像素，1,563 个非黑；可出图，但散射路径错误 |

两张小图均逐项检查头部、通道数和 0–255 取值。非黑指至少一个通道大于 0。第三册校验值 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463` 只用于同环境、同编译选项和旧随机序列的回归，不是跨平台物理真值。无 CUDA 工具链时仍可用上述 `g++` 方式独立编译 CPU；读取地球贴图可指定 `RTW_IMAGES="$PWD/images/texture"`。

### 2.2 定向探针：能出图不代表路径正确

| 测试 | 条件与预期 | 实际观察 |
|---|---|---|
| 第三册介质链接 | 包含 `constant_medium.h`，创建单位球边界和 `constant_medium`，调用 `hit` | `undefined reference to sphere_pdf::sphere_pdf()`；默认 Cornell 没实例化该路径 |
| 第二册自由程 | 单位球直径，消光 0.5，`srand(42)`，每组 200,000 次，预期碰撞率 0.632121 | 方向模长 1 和 7 均为 126,311 次，0.631555；命中时平均物理距离均为 0.834317 |
| 同上改为单叶 BVH | 换加速结构不应改变结果 | 两个模长均为 172,785 次，0.863925；条件均距降至 0.686333 |
| 第二册续射线 | 体事件后射线应从事件位置出发 | 一次样本命中 `z=-0.21975688`，新射线起点仍为 `z=-2` |
| 运动球包围盒 | 半径 1，中心从 (3,0,0) 到原点，快门 0，射线 (3.5,0,-3) 沿 +Z | 球命中，包围盒未命中；包围盒最大 x 为 2，正确值为 4 |
| 平行 slab | 单位盒，(0,0.5,-1) 沿 +Z，区间 [0,10] | 沿边界面进入，`aabb::hit` 却返回 false |
| CPU 镜头 | `srand(42)`，10 万个单位圆盘点，完整圆盘均值应接近 (0,0) | 均值 (0.423552,0.424476)，接近四分之一圆盘质心 |
| 多翻译单元 | 两个 `.cpp` 各包含第三册 `camera.h`，分别定义 `main` 与空函数，再链接 | 76 条 `multiple definition`，含 `interval::Empty`、`degrees_to_radians` 和 `stbi_loadf` 系列 |
| 纹理所有权 | `-fsanitize=address -g`，读取现有地球图，再 `rtw_image b = a;` | 析构时报 double-free，定位 `rtw_image.h:60`。这是显式按值拷贝的复现，不代表默认场景已崩溃 |
| 脚本与参数 | 用 `run.sh` 运行临时 Cornell 程序；另直接无参数启动 `nextWeek` | 前者输出文件以 `Scanlines remaining` 开始，后者报参数错误却返回 0 |

以下是碰撞率探针的核心，可用 `g++ -std=c++11 -O2 -Isrc -Isrc/nextWeek` 编译。它只测事件分布，绕开材质续射线错误。每组重置种子是为了比较方向缩放；不是四次独立实验。

```cpp
#include "bvh.h"
#include "sphere.h"
#include "constant_medium.h"
int main() {
    auto b = make_shared<sphere>(point3(0,0,0), 1, nullptr);
    auto m = make_shared<constant_medium>(b, 0.5, color3(1,1,1));
    bvh_node tree{hittable_list(m)};
    for (auto obj : std::vector<const hittable*>{m.get(), &tree})
        for (double d : {1., 7.}) {
            std::srand(42);
            int count = 0;
            hit_record rec;
            rec.textureCoordinate = {0,0};
            Ray ray({0,0,-2}, {0,0,d}, 0);
            for (int i = 0; i < 200000; ++i)
                count += obj->hit(ray, {0, 4/d}, rec);
            std::cout << d << " " << count << "\n";
        }
}
```

## 3. 从 main 追到一个像素

### 3.1 当前架构：第三册 CPU

实线是默认路径，虚线是可替换或未启用的路径。图中的积分和累积都是 `Camera` 的内部职责，并非现有独立模块。

```mermaid
flowchart LR
    M["main.cpp · cornell_box"] --> C["camera.h · Camera"]
    M --> W["hittable_list.h · world"]
    M --> L["hittable_list.h · lights 代理"]
    C --> R["ray.h · Ray"]
    C --> W
    W --> H["hittable.h · hittable / hit_record"]
    H --> G["sphere.h / quad.h · sphere / quad / box"]
    H --> X["hittable.h · rotate_y / translate"]
    X --> G
    H -.-> B["bvh.h / aabb.h · bvh_node / aabb"]
    H -.-> V["constant_medium.h · constant_medium"]
    V -.-> I["material.h · isotropic"]
    C --> A["material.h · Material / scatter_record"]
    A --> T["texture.h · texture"]
    A --> P["pdf.h · pdf 家族"]
    C --> P
    P --> L
    C --> O["color.h · write_color → P3"]
    C --> S["common.h · std::rand"]
    P --> S
    A --> S
```

### 3.2 主调用关系

```mermaid
flowchart TD
    Main["main.cpp · main → cornell_box"] --> Init["Camera::render → initialize"]
    Init --> Loop["扫描线、像素、分层格循环"]
    Loop --> RayGen["getSampleRay → sample_stratified_square / sample_defocusDisk"]
    RayGen --> Li["Camera::ray_color"]
    Li --> Depth{"depth ≤ 0?"}
    Depth -->|是| Zero["返回黑色"]
    Depth -->|否| Hit{"hittable_list::hit 命中?"}
    Hit -->|否| Miss["返回 background"]
    Hit -->|是| E["Camera::scattered_color → Material::emitted"]
    E --> Mat{"Material::Scatter 成功?"}
    Mat -->|否| Emit["仅返回发光"]
    Mat -->|是| Skip{"scatter_record::skip_pdf?"}
    Skip -->|是| Spec["指定射线递归，乘 attenuation"]
    Skip -->|否| Mix["mixture_pdf::generate / value 与 Material::Scatter_pdf"]
    Mix --> Rec["新射线递归，乘 attenuation × Scatter_pdf / q 再加发光"]
    Spec -->|depth - 1| Li
    Rec -->|depth - 1| Li
    Zero --> Sum["递归逐层返回，render 累加样本"]
    Miss --> Sum
    Emit --> Sum
    Sum -->|还有样本| Loop
    Sum -->|当前像素完成| Write["乘 sample_scale → write_color"]
```

1. **构建场景**。[main.cpp:34](../src/restOfYourLife/main.cpp#L34) 构造五面 Cornell 墙体、向下发光的 Quad（RGB 15）、旋转 15° 再平移的白盒、折射率 1.5 的玻璃球。`world` 顶层 8 项。`lights` 另造同位置同形状、材质为空的 Quad；它只提供方向，真正的发光来自 `world` 中的对象。双份几何手工同步。
2. **像素与相机**。[initialize](../src/restOfYourLife/camera.h#L87) 计算高宽、`w=normalize(lookfrom-lookat)`、`u=normalize(up×w)`、`v=normalize(w×u)`；视口高 $2f\tan(\mathrm{vFov}/2)$，向下扫描。像素中心加上 $((i+U_x)/n-1/2,(j+U_y)/n-1/2)$，其中 $n=\lfloor\sqrt{\mathrm{spp}}\rfloor$，每层一个样本。默认 1000 实取 $31^2=961$，除数也是 961；不是按 1000 除导致变暗。第二册场景 8 的 200 同理实取 196。
3. **生成射线**。[getSampleRay](../src/restOfYourLife/camera.h#L172) 从相机中心或镜头点指向采样位置，方向未单位化，时间均匀取自 [0,1)，沿后续路径保留。默认黑背景、40° 垂直视角、光圈关闭。`Ray::at(t)=o+td`，`getTime()` 是快门时间，不是求交参数。
4. **最近交点**。[ray_color](../src/restOfYourLife/camera.h#L125) 先做深度判断，再查 $t\in[0.001,\infty)$；[列表](../src/restOfYourLife/hittable_list.h#L32) 每次命中就收紧上限。球按近根、远根顺序检查开区间，Quad 检查平面及两个 [0,1] 局部坐标，使用闭区间。盒体在局部空间求交再变回世界。未命中直接返回背景；启用 BVH 时才先测包围盒。
5. **发光与散射**。[scattered_color](../src/restOfYourLife/camera.h#L138) 先取 $L_e$，再查 `Scatter`。`diffuse_light` 正面返回纹理、背面为零，不继续散射。玻璃按 TIR 和 Schlick 选择反射或折射，金属扰动镜面方向，两者直接递归并分量乘 attenuation。此分支不加 $L_e$，当前两种材质不发光，未来混合材质需注意。
6. **非镜面方向**。[mixture_pdf](../src/restOfYourLife/pdf.h#L64) 各以 1/2 选择几何或材质方法，实际只发出一条续射线。`hittable_list::random` 等概率选对象，`pdf_value` 对全部对象做等权平均。Quad 均匀采面积 $q_A=1/A$，转立体角后 $q_{\omega,\mathrm{quad}}=r^2/(A|\mathbf n_L\cdot(-\omega)|)$，$r^2=t^2\|d\|^2$；球外采可见锥，$q_{\omega,\mathrm{sphere}}=[2\pi(1-\sqrt{1-R^2/r_c^2})]^{-1}$，$r_c$ 是到球心的距离。相应支持域外为零。Lambertian 在 `onb` 中余弦采样；各向同性设计为全球均匀。
7. **返回与输出**。[render](../src/restOfYourLife/camera.h#L48) 在像素内按线性 RGB 累加并平均；[write_color](../src/restOfYourLife/color.h#L19) 对正值开平方（近似 Gamma 2，非标准 sRGB），非正值归零，限制到 [0,0.999]，乘 256 截断为 8 bit。ASCII PPM P3 写 stdout，`std::clog` 写进度。没有持久 Film、线性 HDR 输出、曝光或 tone mapping。输入贴图走 `stbi_loadf`（普通 LDR 默认幂 2.2），再量化线性 8 bit、查询时除 255；不是无损浮点管线。

### 3.3 路径权重以及“直接光”的准确含义

设当前点为 $x$，子路径返回 $L_i$，分量乘记为 $\odot$。非镜面路径使用

$$
q(\omega)=\tfrac12 q_{\mathrm{lights}}(\omega)+\tfrac12 q_{\mathrm{material}}(\omega),\qquad
\widehat L=L_e+\left(a\,\frac{k(\omega)}{q(\omega)}\right)\odot\widehat L_i .
$$

- 对 Lambertian，$a=\rho$ 是反照率，$k=\max(0,n\cdot\omega)/\pi$。这里 `attenuation × Scatter_pdf` 刚好等于 $f_s|\cos\theta|$；对一般 BSDF，**物理函数不等于采样 PDF**。理想各向同性体事件中 $k=1/(4\pi)$，没有表面余弦。
- 等价的迭代写法是 $\beta_0=1$，沿途累加 $\beta\odot L_e$，然后令 $\beta\leftarrow\beta\odot a\,k/q$。即使选中了灯，也要除**混合密度**，不能只除选中分量。只要生成与求值一致、支持覆盖非零被积函数，方向积分对给定的子路径估计成立。这是 single-sample mixture MIS，可按 balance heuristic 理解。
- 续射线下一跳命中灯就是该顶点的直接照明；先命中别的散射体再到灯是间接照明。选中灯方向但被挡住时仍递归追踪遮挡物，**没有独立连接光源的 shadow ray，不是显式 NEE**。不能原样保留这条完整贡献再叠加一次 NEE。
- `depth<=0` 在求交前返回黑色，默认上限 50，最后一个允许顶点仍可发光，但再下一跳必为黑。无 Russian Roulette；相对于无限反弹解存在截断偏差。有限深度、几何偏移和材质近似不能靠增加 spp 消除。

## 4. 介质专项审查

### 4.1 正确的部分：距离变换与指数采样

[第二册](../src/nextWeek/constant_medium.h#L24)与[第三册](../src/restOfYourLife/constant_medium.h#L24)的 `hit` 主体一致。先对边界求两次交点（第二次从首根加 0.0001 开始），再与调用者区间和正半轴裁剪。对一个闭合、单连续段的边界，记入口、出口为 $t_0,t_1$；把 `density` 解释为**常量消光系数** $\sigma_t=\sigma_a+\sigma_s$，单位是世界长度的倒数，而非没有单位约定的体素值。则

$$
D=(t_1-t_0)\|d\|,\quad S=-\ln U/\sigma_t,\quad
t_{\mathrm{event}}=t_0+S/\|d\| .
$$

对 $\sigma_t>0$、非零方向和理想均匀 $U\in(0,1)$，$S$ 的密度是 $\sigma_t e^{-\sigma_t s}$。若 $S>D$ 则无碰撞，其概率质量为 $T(D)=e^{-\sigma_tD}$；否则返回体事件。**长度乘回、参数除回都是正确的**。第 2 节的方向缩放试验验证了该部分；固定参数偏移本身并不满足任意尺度不变性。

对有限段，透射率是一个数，自由程是带逃逸分支的随机样本。若先按消光采碰撞，再以权重处理吸收，则体积分中的 $T(s)\sigma_s$ 除以距离密度 $T(s)\sigma_t$，只剩单次散射反照率 $\alpha=\sigma_s/\sigma_t$；无碰撞时 $T(D)/P(\mathrm{escape})=1$。原 `isotropic` 的颜色可作此解释（标量消光、每通道反照率在 [0,1]）。**不能再乘一次 $T$ 或 $\sigma_s$**。若改成在碰撞处随机选择吸收/散射，散射概率已含 $\alpha$，也不能再乘它。

### 4.2 为什么当前结构会出错

- **错误起点**：[第二册 isotropic::Scatter](../src/nextWeek/material.h#L151) 用 `ray_in.getOrigin()` 而非 `record.hitPoint`，方向虽均匀，传播点却退回上一顶点。[场景 8](../src/nextWeek/main.cpp#L397) 的黑/白烟盒和[场景 9](../src/nextWeek/main.cpp#L490) 的蓝烟与空气均走此路径。第三册由相机从命中点发射，设计上避开了该错误，但 [sphere_pdf()](../src/restOfYourLife/pdf.h#L22) 只有声明，[isotropic::Scatter](../src/restOfYourLife/material.h#L195) 的 `make_shared` 令新场景无法链接。
- **重复抽样**：[bvh.h:34](../src/nextWeek/bvh.h#L34) 在单对象叶令 `left=right`，[遍历](../src/nextWeek/bvh.h#L52) 仍调用两次。对确定性几何主要是冗余；对随机介质相当于取两个独立指数距离的较小值，$P(\min(S_1,S_2)>D)=e^{-2\sigma_tD}$。即使第二次收紧到首次命中位置，仍会找出更近的第二次事件。第 2 节中理论错误碰撞率 $1-e^{-2}=0.864665$，与实测相符。**第二册默认烟盒本身在列表中，不应误报为它已经触发双采样。**
- **伪表面记录**：强制 `frontFace=true`、法线 (1,0,0)，不填 UV。`texture_coordinate()` 未初始化 `u/v`，列表复用临时记录时还可能继承前一交点的 UV。第三册 [emitted 调用](../src/restOfYourLife/camera.h#L143) 直接按值传入 UV，第二册基类重载也会转读它们。不要用假法线做偏移、BSDF 或相函数计算。
- **能力边界**：改变 `texture` 只改事件颜色，不改距离分布；没有非均匀消光、独立 `Tr`、连续段迭代、介质状态或 Null Collision。两次边界命中不覆盖一般凹体的多段穿越。数学上“本次未碰撞”的指示变量可估计单段 $T$，但混合场景的 `world.hit` 还包含实体遮挡，不能当通用阴影透射率接口。
- **HG 可行性**：临时可在 `pdf` 中保存入射方向与 $g$，并同步改 `Scatter_pdf`；但这会复制相函数公式且保留假交点与 RNG 耦合。建议 `PhaseFunction` 单独提供 `eval / pdf / sample`，与 BSDF 共享方向约定而非继承材质。

## 5. 质量清单与优先级

“已确认”指可由控制流直接确定或已复现，**不代表默认 Cornell 一定触发**。P0 阻断可靠基线或体积正确性，P1 在启用相应功能前修复，P2 为健壮性或维护问题。

### 5.1 已确认的问题

| 优先级 | 位置与事实 | 后续处理与回归 |
|---|---|---|
| P0 | 第 4 节的介质链接失败、第二册续射线起点、单叶 BVH 二次采样 | 分别用构造链接、起点等于事件点、碰撞率与加速结构无关三个测试锁定。不要把第二册历史图当真值。 |
| P0 | [interval.h:40](../src/restOfYourLife/interval.h#L40)、[aabb.h:94](../src/restOfYourLife/aabb.h#L94)、[common.h:15](../src/restOfYourLife/common.h#L15)、[rtw_image.h:10](../src/restOfYourLife/rtw_image.h#L10) 等在头中定义外部符号和 `STB_IMAGE_IMPLEMENTATION`；双翻译单元链接已失败 | 普通小函数 `inline` 或移入实现文件；静态成员唯一定义；stb 实现在每个最终程序中恰好一份。 |
| P1 | [sphere.h:131](../src/restOfYourLife/sphere.h#L131) 的起始盒上角使用终点；[aabb.h:59](../src/restOfYourLife/aabb.h#L59) 平行且在面上会算出 `0×∞`；[第 40 行](../src/restOfYourLife/aabb.h#L40) 默认分支返回悬空引用 | 两端分别构盒取并；零方向显式判 slab 内外；非法轴断言并安全处理。测负向运动、边面角、正负零及 BVH/暴力一致性。 |
| P1 | [vec3.h:46](../src/restOfYourLife/vec3.h#L46) 只在 $[0,1)^2$ 拒绝采样，CPU 景深偏向一侧；默认第三册光圈为零 | 改为对称圆盘或 concentric mapping；检验四象限、均值和 $E[r^2]=1/2$。 |
| P1 | [rtw_image.h:59](../src/restOfYourLife/rtw_image.h#L59) 拥有两块裸内存却可浅拷贝；ASan 已复现。`load` 再次调用也会覆盖旧指针 | 禁拷贝并支持安全移动，或用 RAII 数组；先加载到临时所有者再替换。测试成功、失败、重新加载、析构。 |
| P1 | [列表采样](../src/restOfYourLife/hittable_list.h#L46) 对空集合做倒数并可能索引 `objects[0]`；[相机](../src/restOfYourLife/camera.h#L156) 无条件构造混合 PDF，无有限正分母检查 | 无灯时只采材质且权重为 1；零贡献直接结束，非法 PDF 记录并定位，不能用任意 epsilon 偷改分母。 |
| P1 | [metal::Scatter](../src/restOfYourLife/material.h#L80) 对 fuzz 后落入表面下方的射线仍返回 true，与第二册及设备实现不同；非零 fuzz 仍走 `skip_pdf` | 保留 legacy 外观作回归，明确不是有可求值 PDF 的物理粗糙金属。先测掠射半球，再决定是否另加微表面 BSDF。 |
| P1 | [run.sh:57](../script/run/run.sh#L57) 合并 stdout/stderr，且不转发场景号；[nextWeek/main.cpp:48](../src/nextWeek/main.cpp#L48) 捕获参数错误后返回成功 | 分离图像、诊断和计时流，参数错误返回非零；按 PPM token 而非文件是否存在验收。 |
| P2 | [hittable_list.h:7](../src/restOfYourLife/hittable_list.h#L7)、[sphere.h:8](../src/restOfYourLife/sphere.h#L8) 跨引用第二册，同名 include guard 掩盖差异；`clear()` 未清 bbox；[bvh_node](../src/restOfYourLife/bvh.h#L32) 空范围没有递归终止条件 | 改为本目标自洽的 include；空集合显式表示；测试 clear 后重建及空场景。 |
| P2 | [color.h:26](../src/restOfYourLife/color.h#L26) 清 NaN 后又从原始通道读值；目前 `linear_to_gamma` 的比较恰使 NaN 变黑，正无穷会饱和。`sqrt_spp` 截断且输入 0 会除零 | 在 Film 累积前检查非有限样本并计数；记录请求/实际 spp，拒绝非法配置。 |

### 5.2 潜在风险（注明触发条件）

| 条件 | 证据、影响与建议 |
|---|---|
| 复用方向采样基做切线空间变换 | [onb](../src/restOfYourLife/orthonormalbasis.h#L9) 与相机基手性相反。现有轴对称 PDF 不受影响，但不能直接假定它是右手切线框架。推导见 [方向与坐标系](math-conventions.md#2-方向坐标系与颜色)。 |
| 介质极薄、方向缩放、相机在边界、零或负消光 | [constant_medium.h:28](../src/restOfYourLife/constant_medium.h#L28) 的 0.0001 与主射线 0.001 都在参数域，实际偏移随方向长度变化；负消光可产生倒退事件，`rand()` 可取 0 使 `log(0)` 非有限。真空单独处理，拒绝负系数，指数采样用开区间，几何偏移与体段端点分开。 |
| 新增球灯、变换灯、多种材质 | [sphere.h:79](../src/restOfYourLife/sphere.h#L79) 在球内根号为负、远距离有相减消失，按时间 0 采运动灯；`translate/rotate_y/bvh_node` 未转发采样，继承 [默认固定方向与零 PDF](../src/restOfYourLife/hittable.h#L35)。前者若生成和求值都用同一静态代理，可能只是效率差；后者违反采样契约。球面 UV 使用迎射线法线，内外看同一点会翻转。 |
| 退化输入与可移植性 | [quad.h:17](../src/restOfYourLife/quad.h#L17) 的共线边、零半径球、相机 up 与视线平行会导致除零；[vec3.h:14](../src/restOfYourLife/vec3.h#L14) 匿名结构体与 union 别名依赖编译器行为。保持现有数学语义，先加参数校验与严格编译检查。 |
| 扩展对象寿命或并行 | [pdf.h:11](../src/restOfYourLife/pdf.h#L11) 的多态基类缺虚析构；目前由具体类型 `make_shared` 转换不等同于已经泄漏。`hittable_pdf` 借用列表，若跨场景缓存会悬空。`std::rand` 是共享序列，不保证跨平台线程安全；即使 libc 加锁，调度仍会改变样本归属。现有 CPU 串行，不声称已观察到数据竞争。 |
| 交叉使用未跟踪 GPU 实验 | `cuda_restOfYourLife_ai_version/main.cu:201` 把互不相连的叶子以索引 0 作根，`cuda_bvh.h:249` 没有收紧最近距离，`cuda_ray_tracing_kernel.cu:210,282` 额外乘 PDF、重复采 (0,0) 分层格。该实验和根目标不同，不选作正确性或速度基线。 |

### 5.3 设计与性能建议（不是实测瓶颈）

[每次非镜面递归](../src/restOfYourLife/camera.h#L156) 创建共享 PDF，几何列表线性遍历，灯列表求值遍历所有代理，`scattering_pdf=0` 时仍先递归；[BVH 构造](../src/restOfYourLife/bvh.h#L40) 每层完整排序，扫描线刷新与 P3 文本输出也混在计时路径里。先分段计时和统计调用次数，再决定是否采用值类型 PDF、提前结束零贡献、`nth_element` 或 tile 并行。小 Cornell 场景不能预设 BVH 一定更快。CUDA 的迭代 `throughput` 写法可作参考，不建议继续复制整套类。

## 6. 从官方场景反推最小需求

核对了 [PBRT-v4-scenes 的 disney-cloud.pbrt](https://github.com/mmp/pbrt-v4-scenes/blob/30cf4a0346ae5a80a2d7a530a3ef7d0fa4f70572/disney-cloud/disney-cloud.pbrt) 和[目录](https://github.com/mmp/pbrt-v4-scenes/tree/master/disney-cloud)。这里的目标是**该仓库提供的 quarter 数据场景**，不假设它与 Disney 原始全分辨率数据相同。未下载、解码体数据，也没有运行 PBRT 出参考图；以下区分文本可知参数与仍需验证的量。

| 官方配置 | 本项目需要实现或校准的内容 |
|---|---|
| `volpath`，maxdepth 100；Sobol，1024 spp；RGB Film 1280×720、EXR | 先以同长宽比的小图验证；分别记录采样器、深度语义、重建滤波、曝光与线性输出。对齐场景不要求先实现 Sobol 或完整光谱。 |
| 相机前有 `Scale -1 1 1`；Eye (648.064, −82.473, −63.856)，Target (6.021, 100.043, −43.679)，Up (0.273, 0.962, −0.009)，FOV 31.07° | 横幅画面短边为垂直方向。PBRT [LookAt](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/util/transform.cpp#L81) 以 `up × forward` 为右，本项目用 `up × (−forward)`；官方 X 翻转可能已由基差吸收。比较中心、四角和左右非对称标志物，不再盲目翻一次。 |
| Uniform Infinite `L=(0.03,0.07,0.23)`；Distant `to=(-0.5826,-0.7660,-0.2717)`、`L=(2.6,2.5,2.3)` | 从散射点指向太阳的方向是 `normalize(from-to)`，默认 from 为原点。太阳是方向离散质量，仅靠连续相函数随机游走几乎必然漏掉它。PBRT 对光谱做 photometric 缩放；先在真空和已知反射率平面上分别标定天空、太阳，不把 RGB 字面值直接等同于 EXR 数值。 |
| 地面 `disk`，平移 (0,−1000,0)，均匀缩放 2000，绕 X −90°，漫反射率 0.2 | 最终使用半径 2000、朝 +Y 的水平圆盘。调试可用 Quad，但需标为近似；地面反弹影响云底。 |
| `wdas_cloud_quarter.nvdb`，`nanovdb`，$\sigma_a^0=0,\sigma_s^0=1,g=0.877$，`scale=4` | 默认查找 float `density`；在相同世界长度单位下 $\sigma_t(x)=\sigma_s(x)=4\rho(x)$，反照率为 1（非真空）。scale 只用一次。加载后核对类型、背景、范围、变换、包围盒及有无 temperature；不能仅凭文件名推断体素分辨率。 |
| 先 `MakeNamedMedium`，之后才在嵌套块中平移 (−9.984,73.008,−42.64)、缩放 (206.544,140.4,254.592) 并建半径 1.44224957031 的球；`Material "interface"`，内部 cloud、外部真空 | **此变换作用于边界球，不是给密度网格再套一遍变换。** 它是无 BSDF 的椭球界面，不是玻璃球。按定义时的介质变换和 NanoVDB 自带映射查密度。只有证明有效密度支撑位于界面内且外部为零后，才可用密度包围盒裁剪代替显式边界。 |

### 6.1 建议固定的数学契约

以下限定为**非发光介质、标量消光、RGB 辐亮度**，已能覆盖此云场景。相函数归一化到立体角。若以后需要有色消光，必须设计通道选择概率和每通道权重，不能把 RGB 消光逐分量求距离后任取一个。

**空间和密度。** 保留几何 `Ray` 的任意方向；积分入口把区间换成世界距离 $s=t\|d_w\|$、$\hat d_w=d_w/\|d_w\|$。点按 $p_w=o_w+s\hat d_w$、$p_m=M_{m\leftarrow w}p_w$、$p_i=\mathrm{worldToIndexF}(p_m)$ 查询。这里 NanoVDB 的 world 指网格所处的介质坐标。仿射变换对点带平移，对向量不带平移；变换到索引空间后若沿用 $s$，**不要再归一化索引方向**。若另有归一化必须同步换端点与长度。稠密网格先定义格点/体素中心约定；NanoVDB 使用其自身坐标，不擅加半格。

对于 $i=\lfloor p_i\rfloor$、$f=p_i-i$，取 $b_0(u)=1-u,b_1(u)=u$：

$$
\rho(p_i)=\sum_{a,b,c\in\{0,1\}}\rho_{i+(a,b,c)} b_a(f_x)b_b(f_y)b_c(f_z).
$$

权重非负且和为 1，故八点最大值是该插值单元上界。局部 Majorant 单元要覆盖**所有相交插值单元的支撑点**，含邻格、背景及边界；负索引用 floor，不能向零截断。先验证仿射标量场重建，再测非均匀缩放、边界和负坐标。

**Ray Marching 与随机跟踪。** 令 $T(D)=\exp[-\int_0^D\sigma_t(x(s))\,ds]$。分段中点积分用 $T_h=\exp(-\sum_i\sigma_{t,i}\Delta s_i)$，末段按真实余长截断。单次散射可前向累积 $T_i\,j_i(1-e^{-\sigma_{t,i}\Delta s_i})/\sigma_{t,i}$，其中 $T_i$ 是到该段起点的透射率，$j_i$ 已含 $\sigma_s$、相函数、光源和到光源的遮挡/透射；零消光取极限 $T_i j_i\Delta s_i$，尾端加 $T_h L_{\rm end}$。均匀常源段可精确，普通变密度有限步长有离散偏差；单散射还缺高阶项，不能和多散射图直接算“步长误差”。

**贯穿 M4–M8 的解析测试：逆向照明的均匀平板。** 相机从近侧沿法线看入厚度 $D$ 的平板，方向光从远侧沿同一直线照向相机，无其他光源和反射面。只统计恰好一次散射，剔除直达项。相机至事件距离为 $s$，事件至远侧为 $D-s$，两段透射率之积恒为 $e^{-\sigma_tD}$。设 $L_\delta$ 为方向光的积分强度，则

$$
L^{(1)} = L_\delta\,p(\mu=-1)\,\sigma_s D\,e^{-\sigma_t D}.
$$

先取 $g=0$，再取正 $g$。这一个测试能同时检查方向光符号、HG 前向峰、主路径与阴影透射率、散射系数是否只计一次。Marching 随步长减小应收敛到它；随机跟踪用独立批次均值比较。

对每段有界 $M(s)\ge\sigma_t(s)\ge0$，按速率 $M$ 的非齐次 Poisson 过程采候选。常值段增量 $\Delta s=-\log(1-U)/M$，密度 $M e^{-M\Delta s}$；跨段可重新采指数或传递剩余光学厚度，不能直接带着旧速率的剩余距离。$M=0$ 跳过，越界不生成事件。

| 算法 | 估计对象与权重 | 条件与验证 |
|---|---|---|
| Delta Tracking | 候选按 $\sigma_t/M$ 接受为真实消光，否则是 Null，原方向继续且不耗深度。建议先用加权吸收：真实事件乘 $\alpha$，逃逸乘 1。也可直接按 $\sigma_a/M,\sigma_s/M,1-\sigma_t/M$ 分类，吸收结束、散射不再乘 $\alpha$。两种选一。 | 合法上界、正确候选过程、无任意步数截断时得到正确自由程分布。测逃逸率、事件 CDF、均匀极限及 Null 数。 |
| Ratio Tracking | 阴影段单独生成候选，$\widehat T=\prod_i(1-\sigma_t(x_i)/M_i)$，空乘积为 1。不采真实散射，不改主路径状态。 | 由 Poisson 乘积期望得 $E[\widehat T]=T$；这里要求合法上界以保证非负，并与 Delta 共用遍历。常量 $M=\sigma_t$ 时退化为 0/1，不能保证任意配置下方差都小。 |

上界违规应记录位置、密度和单元并让验证失败，不能悄悄把接受率截到 1。3D DDA 只产生按世界距离排序、首尾衔接的 $[s_0,s_1)$；轴平行设下一交点为无穷，负向起于格面时选进入侧，同时过多个面时推进所有并列轴。小网格穷举支撑点给出保守性依据，随机抽查只能发现反例。

**HG。** 采用 PBRT 的双向外约定，$\omega_o=-\hat d_{\rm in}$ 指向前一顶点，$\omega_i$ 指向下一顶点，$\mu=\omega_o\cdot\omega_i$。则

$$
p(\omega_o,\omega_i)=\frac{1-g^2}{4\pi(1+g^2+2g\mu)^{3/2}},\quad |g|<1.
$$

$g>0$ 的前向峰在 $\mu=-1$；若改用传播方向夹角，分母才是减号。可取独立均匀 $U,V$，$\phi=2\pi V$，$\mu=-[1+g^2-((1-g^2)/(1+g-2gU))^2]/(2g)$，绕 $\omega_o$ 建基；$g=0$ 用 $1-2U$，小 $g$ 避免消去误差。实际生成的 PDF 要与求值一致；精确按 HG 采样时 $p/q=1$。验 $\int p\,d\omega=1$、$E[\mu]=-g$、$g=0$ 各向同性和 `g=0.877` 前向峰。若限制极端 $g$，采样与求值须共用同一有效参数并记录。

**NEE 与 MIS。** 先把主段事件权重计入 $\beta$，再从该点选灯。灯选择概率 $P_l$，条件方向 PDF $q_l$，联合密度 $p_L=P_lq_l$。非 Delta 灯一次连接贡献为

$$
\Delta L=\beta\odot F(\omega_i)\odot L_i\,V\,\widehat T_{\rm shadow}\,w_L/p_L .
$$

$V$ 是到光源前的几何可见性；透明介质界面只切换介质，普通实体阻挡直连，镜面折射链由路径延续处理。表面 $F=f_s|\mathbf n\cdot\omega_i|$，体积 $F=p$，绝无表面余弦。主段与阴影段不同，后者的 $T$ 不可漏。方向光按离散质量处理，抽中后除以选灯 PMF，权重 1，不把 `PDF_Li=0` 当分母。

- **首版先分工**：太阳仅用 NEE；常量天空仅在逃逸时计入；面灯若完全由 NEE 覆盖，就不重复累加非 Delta 延续紧接着命中该灯的发光。相机直见、上次为 Delta、未参与 NEE 的灯保留完整贡献。穿越无材质界面或 Null 不重置“上次真实顶点”。
- **再加 MIS**：相同端点、相同立体角测度、每策略各一份时，可用 $w_L=p_L^2/(p_L^2+p_B^2)$，延续命中灯用互补权重，$p_B$ 是 BSDF 或相函数的实际方向 PDF。需保存上个真实顶点、PDF 和 Delta 标志。对标量模拟自由程、独立无偏阴影估计，两策略在给定方向下都含同一段期望透射率，可用不依赖随机透射率样本的互补方向权重。不要把随机 $\widehat T$ 当方向 PDF，也不要把这种简化直接推广到光谱或不同自由程策略的路径空间 MIS。
- 深度只计真实表面散射和真实体散射。Russian Roulette 在存活概率 $p_{\rm survive}>0$ 时以该概率继续并除以它，条件期望不变；有限硬上限仍然截断。对比时统一“最后允许的直连/发光”语义。

### 6.2 PBRT-v4 对照索引

以 [PBRT-v4 b606ad9](https://github.com/mmp/pbrt-v4/tree/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9) 为源码参照，理论见 [第 11 章 Volume Scattering](https://pbr-book.org/4ed/Volume_Scattering)、[第 13 章 Surface Reflection](https://pbr-book.org/4ed/Light_Transport_I_Surface_Reflection)、[第 14 章 Volume Rendering](https://pbr-book.org/4ed/Light_Transport_II_Volume_Rendering)。

| 参考位置 | 借鉴什么；本项目的取舍 |
|---|---|
| [cpu/integrators.h · ImageTileIntegrator / RayIntegrator](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/cpu/integrators.h#L80) | 分开图像调度、相机采样和单射线辐亮度；本项目用普通 render 函数和一个 Li 接口即可。 |
| [media.h · MediumProperties / MajorantGrid / DDAMajorantIterator](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/media.h#L73)、[SampleT_maj](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/media.h#L735) | 借鉴点查询、区间遍历与事件处理分离、规范化方向时同步改 tMax。先用标量单段，后加 DDA；不复制光谱回调模板。 |
| [media.cpp · NanoVDBMedium](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/media.cpp#L511)、[media.h · SamplePoint](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/media.h#L599) | 核对 grid handle、`worldBBox`、`worldToIndexF`、一阶过滤和上界邻域。该版本 NanoVDB 初始化 64³ Majorant Grid，只作为待测配置，不预判最优。 |
| [util/scattering.h · HG](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/util/scattering.h#L49)、[util/sampling.h 声明](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/util/sampling.h#L54)、[util/sampling.cpp 实现](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/util/sampling.cpp#L348) | 核对正号、方向框架和小 g 分支。PBRT 对 g 限幅到 ±0.99；本项目可先明确支持范围并测试，不必重写 onb。 |
| [cpu/integrators.cpp · SimpleVolPathIntegrator::Li](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/cpu/integrators.cpp#L834)、[VolPathIntegrator::Li](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/cpu/integrators.cpp#L953)、[SampleLd](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/cpu/integrators.cpp#L1273) | 读事件分类、真实散射、直连、阴影段 Ratio Tracking 和重复计数。PBRT 有光谱概率比 `r_u/r_l` 和 Null 路径处理；本项目先做第 6.1 节标量方案，不声称等价复刻。 |
| [lights.cpp · DistantLight::Create](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/lights.cpp#L246)、[UniformInfiniteLight::SampleLi](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/lights.cpp#L956) | 区分 Delta 与连续光源。该版本对允许不完整 PDF 的均匀天空可不采样，故天空仅由路径逃逸估计是合理起点。 |

不宜先搬入完整光谱、TaggedPointer 分发、CPU/GPU 双编译、专用 allocator、通用场景解析器、完整 BxDF 库或 Wavefront 队列。当前只需 C++ 场景构造函数、少量运行参数和可替换的计算模块；PBRT 作为外部参考程序，不链接进项目。

## 7. 渐进式目标架构与第一个任务

### 7.1 复用判断与变更范围

| 处理 | 类和模块 | 理由与限制 |
|---|---|---|
| 可原样保留 | `onb`、`moving_center::at`、`point3/color3` 别名、`solid_color`、`checker_texture`、`box()`、`stb_image` 上游文件 | 现有语义足够；`onb` 输入非零，适用于轴对称采样。原样保留指算法与行为，不妨碍整理副本的 include。三册及 CUDA 原始源码均保留作历史快照。 |
| 少量修改 | `vec3`、`Ray`、`interval`、`aabb`、`sphere`、`quad`、`hittable_list`、`bvh_node`、`rotate_y/translate` | 保留数学及相交逻辑，修第 5 节边界问题，随机工具移出数学层；`Ray` 补距离转换，现有刚体变换不承担非均匀缩放。 |
| 保留算法，改变所有权或接口 | `texture_coordinate`、`texture`、`image_texture/rtw_image`、`perlin/perlin_noise_texture`、`cosine_pdf`、`hittable_pdf`、`mixture_pdf`、`sphere_pdf` | 明确初始化与 RAII；程序纹理构造使用独立场景随机流。原方向采样保留作 Legacy 对照，改显式传样本，不让场景构造消耗渲染序列。 |
| 分拆或重新设计 | `Camera`、`hittable/hit_record` 的采样和体事件职责、`Material/scatter_record`、`lambertian/metal/dielectric/diffuse_light` 的散射契约、`constant_medium/isotropic` | 相机保留投影；表面保留求交，不再随机采距离；材质保留现有模型作适配，分离 BSDF 值、PDF、Delta 和发光。体事件独立于材质。 |
| 新增，按需落地 | `RenderConfig / render`、`Film`、`Scene`、`Sampler`、`Integrator`、`Light`、`MediumInterface`、`Medium`、`PhaseFunction`、`DensityField`、跟踪算法、`MajorantGrid/DDA`、`Stats` | 先做核心调度和 Legacy 表面适配，只有引入第二种策略时才增加相应多态。 |

### 7.2 目录结构：先完整复制，再在副本内逐步拆分

初始化时直接将第三册的 `main.cpp` 和全部头文件放在 `volumn-cloud-renderer/` 顶层，不额外嵌套 `restOfYourLife/`。以下是后续演进目标，不是首次复制时的结构。

```text
CMakeLists.txt
src/
  inOneWeekend/  nextWeek/  restOfYourLife/  cuda_restOfYourLife/  # 旧入口保留
  external/                     # 只读复用现有 stb
volumn-cloud-renderer/          # 仓库根目录下，与 src/ 同级
  CMakeLists.txt                # 新渲染器独立 CPU 构建入口
  renderer/                     # 从本目录内的第三册副本逐步提取
    core/       math, ray, interval, transform, sampler, stats
    geometry/   hittable, surface_hit, sphere, quad, disk, instances, bvh
    shading/    texture, material, bsdf, light
    media/      medium, phase, density_field, dense_grid, nanovdb_field
                tracking, majorant_grid, dda
    render/     camera, film, render, integrator, legacy_surface, march, volpath
    io/         stb_image_impl.cpp, ppm, linear_image
  app/          main.cpp, config, scenes/{cornell,slab,disney_cloud}
  tests/        geometry, sampling, medium, transport, smoke
  benchmarks/   固定配置与统计脚本；大图和体数据另设可配置路径
docs/           architecture-review.md
```

新 CPU 库只服务新渲染器入口与测试，不链接旧教程的同名类。可为新目标单独采用 C++17（如需 `std::optional`、inline variable），**不是**拆分的先决条件。新目录可独立配置 CPU 构建，不依赖根工程的 CUDA 检测；NanoVDB 只在启用对应 reader 时要求。

### 7.3 核心接口草案

仅表示职责、输入和单位，省略成员、构造、错误返回及前置声明。沿用 `Ray/vec3/color3`。先把旧递归原样放进 `LegacySurfaceIntegrator`，不要在搬移时同步改成迭代器。

```cpp
struct RenderConfig {
    int width, height, spp, maxDepth, threads;
    std::uint64_t seed;
};
struct CameraSample { double filmX, filmY, lensU, lensV, time; }; // 连续像素坐标
class Sampler {
public:
    void startPixelSample(int x, int y, int sampleIndex);
    double next1D();                 // [0,1)，指数采样另提供开区间
    CameraSample cameraSample();     // 分层、镜头、快门
};
class Camera {
public:
    Ray generateRay(const CameraSample&) const; // 不查场景、不累积
};
class Film {
public:
    void addSample(int x, int y, color3 linearL);
    color3 mean(int x, int y) const; // 线性和 / 实际计数
    void writePPM(std::ostream&) const;
    void writeLinear(std::ostream&) const;
};
struct SurfaceHit {
    double t; point3 p; vec3 ng; bool frontFace; // ng 为未翻转的几何外法线
    texture_coordinate uv;
    const Material* material; const Light* emitter;
    MediumInterface media;            // inside / outside；无材质界面不散射
};
class Scene {
public:
    bool intersectSurface(const Ray&, interval tRange, SurfaceHit&) const;
    color3 environment(vec3 wi) const;
    LightSample sampleLight(point3 p, double time, Sampler&) const;
    double lightPdf(point3 p, vec3 wi, double time, const Light&) const;
    double visibilityTr(const ShadowSegment&, Sampler&, Stats&) const;
};
class Integrator {
public:
    virtual ~Integrator() = default;
    virtual color3 Li(const Ray&, const Scene&, Sampler&, Stats&) const = 0;
};
void render(const RenderConfig&, const Scene&, const Camera&,
            const Integrator&, Film&, Stats&);
```

- `render` 负责 tile/像素/样本循环和进度，配置构造相机与积分器，`maxDepth` 由积分器持有。Sampler 由 seed 初始化，后续每个 worker 有独立实例，按 (seed,x,y,sampleIndex,维度或子流) 定位；场景和路径流独立。迁移期先保留单线程 legacy 消耗顺序。非平方 spp 要么使用精确 N 样本策略，要么报告实际数量，不能只采平方网格的前 N 格而遗漏部分像素面积。
- Scene 持有几何、材质、光源、介质及加速结构的生命周期；交点内借用稳定地址。面灯注册时复用同一形状，移除空材质代理的重复构造。`LightSample` 返回方向、辐亮度、端点/无限远、选择 PMF、条件 PDF 或离散质量、Delta 标志；`lightPdf` 包含选择概率。`ShadowSegment` 携带时间、起始介质和可见区间，有限灯排除目标端点。
- `BSDF::eval/pdf/sample` 分别计算 $f_s$、连续方向密度与样本；建议 Sample 直接返回**已除采样概率的延续权重**、方向、PDF 和 Delta 标志，不让调用方再除。`PhaseFunction` 下方采用显式 value/pdf，便于检验。Film 与图像写出分离，先支持 PPM 和简单线性 PFM/浮点缓冲，EXR 可在实验工具中转换。

```cpp
struct Segment {
    point3 origin; vec3 unitDir; double s0, s1, time; // s 为世界长度
};
struct Coeff { double sigmaT; color3 albedo; };       // alpha = sigmaS / sigmaT
struct PhaseSample { vec3 wi; double value, pdf; };
struct PhaseFunction {                               // 初期只需 HG，g=0 即各向同性
    double g;
    double eval(vec3 wo, vec3 wi) const;
    double pdf(vec3 wo, vec3 wi) const;
    PhaseSample sample(vec3 wo, Sampler&) const;
};
struct DensityField {
    virtual ~DensityField() = default;
    virtual double density(point3 pMedium) const = 0; // 内部处理 index 变换
};
struct Medium {
    Coeff at(point3 pWorld) const;
    PhaseFunction phase;
    MajorantIterator segments(const Segment&) const; // 单段或 3D DDA
};
struct MediumSample {
    enum Kind { Escape, Scatter, Absorb } kind;
    double s; color3 weight; // 仅距离/事件权重；不含相函数，不向外暴露 Null
};
MediumSample sampleFreeFlight(const Medium&, const Segment&, Sampler&, Stats&);
double estimateTr(const Medium&, const Segment&, Sampler&, Stats&);
```

同一 Medium 可切换自由程和 Tr 策略，策略由积分器配置选择，不在 `density()` 内分支。均匀介质不必分配网格；变密度场由 DenseGrid、NanoVDBField 适配。初期只支持真空和明确内外关系的非重叠介质，摄像机初始介质显式给出；遇重叠需另定义叠加或优先级，不能默认“最后命中的覆盖”。

```mermaid
flowchart TD
    Driver["render · Config / Sampler / Camera"] --> Li["Integrator::Li"]
    Li --> Near["Scene::intersectSurface · 最近确定性表面或界面"]
    Near --> Free["当前介质内 sampleFreeFlight，截到最近表面"]
    Free -->|吸收| End["返回累计 L → Film"]
    Free -->|真实散射| Phase["乘事件权重，使用 PhaseFunction"]
    Free -->|逃逸| At{"到达什么?"}
    At -->|无材质界面| Cross["只更新介质，沿原方向继续"]
    Cross --> Near
    At -->|天空| Sky["按上一步策略计环境光"]
    Sky --> End
    At -->|实体| Surf["按策略计发光，使用 BSDF"]
    Surf --> Direct["适用时 NEE：Light → visibilityTr"]
    Phase --> Direct
    Direct --> Next["采样延续，更新 beta、PDF、深度与介质"]
    Next -->|继续| Near
    Next -->|终止| End
```

界面处按**出射方向与几何外法线**选择内外介质，反射不换侧，透射才换侧。真空段等价于 Escape、权重 1。真实散射从事件位置继续；Null 在采样器内部前进，不做 NEE、不改变方向、不消耗散射深度。阴影查询遍历相同的确定性界面，逐段相乘 `estimateTr`，遇阻挡返回 0；不能对同一阴影段先抽一次“是否碰撞”再乘独立的 Tr。

### 7.4 DeepSeek 实现指引（M0）

**第一步：创建 Git 分支。** 在仓库根目录从 `main` 新建并切换到 `volumn-cloud-rendering`。Git 分支名不能包含空格，因此用连字符连接。保留现有工作区修改，不自动提交或推送。

```bash
git status --short --branch
git switch -c volumn-cloud-rendering main
```

**第二步：完整复制第三册。** 在仓库根目录新建 `volumn-cloud-renderer/`，复制 [src/restOfYourLife/](../src/restOfYourLife/) 下的全部内容，不移动、不删减、不在原目录上重构。首次复制后先验证两边完全一致，再开始改动副本。

```bash
test "$(git branch --show-current)" = volumn-cloud-rendering &&
  mkdir volumn-cloud-renderer &&
  cp -a src/restOfYourLife/. volumn-cloud-renderer/ &&
  diff -qr src/restOfYourLife/ volumn-cloud-renderer/
```

复制完成的标志：`diff` 无输出且退出码为 0，当前基线共 21 个文件，入口为 `volumn-cloud-renderer/main.cpp`。以上命令只用于首次初始化；若分支或目录已存在，检查已有进度，不要重复覆盖。

**第三步：只在新目录内建立 CPU 回归基线。**

1. 按第 2 节保存原版 Cornell 小图。新目录增加独立的 CMake 构建入口，支持从仓库根执行 `cmake -S volumn-cloud-renderer -B build/volumn-cloud-renderer`，无需 NVCC。保留原工程四个目标及其源码。
2. 复制不等于已能独立编译。在副本中把 `nextWeek/...`、`restOfYourLife/...` 改为指向副本内的头；原 `rtw_image.h` 的 `../external/stb_image.h` 相对路径也会失效。可将仓库的 `src/external/` 加入新目标私有 include 路径，通过 `#include "stb_image.h"` 复用依赖。清理副本的 ODR 问题，确保 stb 仅有一份实现。
3. 让新入口接受可选宽度、spp、深度和种子；不带参数仍为原配置。保持原相机、求交、分层次序、`std::rand` 调用次序和输出公式。旧默认种子语义对应 `srand(1)`。
4. 注册 CTest：双翻译单元包含核心头并链接、64² Cornell 小图头及像素校验、同 seed 重复运行、参数错误非零退出。图像和日志分流。另建第 2 节介质链接与统计问题的回归用例，明确标注尚未修复的预期失败。已知会链接失败的探针应单独构建，不让它阻断默认构建；核对具体失败原因，不能将任意编译错误当成预期结果。

M0 不更换 RNG、不修材质外观、不引入新体积算法。第 7.1 节的修改建议和后续里程碑均针对新目录中的实现，原三册和 CUDA 源码保持不变。

## 8. 开发里程碑与验收

顺序按依赖而非教材章节安排。每阶段先留可运行的对照，再增加新策略。表中数值是建议验收门槛，不是本次已经跑出的结果。

| 阶段 / 前置 | 目标与具体改动 | 理论与测试 | 验收标准 | 主要风险 |
|---|---|---|---|---|
| **M0 基线** / 当前工程 | 按 7.4 建分支、完整复制，再在副本中建立 CPU-only 构建、可调小图、CTest、ODR 清理 | 复制后立即做目录差异检查；再测无 CUDA 配置、双翻译单元链接和确定性回归 | 分支为 `volumn-cloud-rendering`；新目录 `volumn-cloud-renderer/` 可独立构建，原源码未改；同环境 64²/4/8 与第 2 节字节一致，实际 16,384 个相机样本 | 误用旧头文件、覆盖原代码、随机序列漂移 |
| **M1 拆职责** / M0 | 先提取线性 Film 和场景工厂，再迁移 `ray_color/scattered_color` 到 LegacySurfaceIntegrator，最后提取 render 循环与 CameraSample | 线性期望与显示编码；对照若干主射线、像素和整图 | 原参数与样本次序下 PPM 不变；Camera 不查 world、不写流；Film 能导出线性均值 | 拷贝纹理、错用引用、重复 gamma、改变深度边界 |
| **M2 可控采样与几何** / M1 | 注入 Sampler 至相机、材质、灯、程序纹理；修镜头、运动球、slab、空集合、BVH 单叶和资源所有权；保留 legacy 模式 | 分层与独立随机流、解析求交；测非平方 spp、四象限、随机射线、ASan/UBSan | 新模式精确记录实际 spp；固定种子重复一致；至少 10,000 条非歧义射线 BVH 与列表命中一致；第 2 节几何与拷贝反例消失 | 换 RNG 后不再要求旧 hash；共面等距命中要定义 tie-break |
| **M3 表面光照接口** / M2 | 独立 BSDF、Quad Light、Uniform Infinite、Distant、真空可见性；保留旧混合策略，新增显式 NEE | Lambertian $L_o=\rho L_{\rm env}$；方向光照平面、遮挡物、镜面见灯 | 空灯无崩溃；真空无遮挡 Tr=1；直连与高样本参考在预设统计误差内，无重复亮度 | Delta 被当连续 PDF；灯选择 PMF 漏乘；太阳方向反转 |
| **M4 均匀介质** / M2、M3 | 引入 MediumInterface、确定性段、Homogeneous、独立 Tr 和指数自由程；新主线替代假表面事件，恢复各向同性样例 | Beer–Lambert、逃逸质量、单次散射反照率；用第 2 节探针、纯吸收板、相机在内、界面穿越 | 双模长与 BVH/列表均符合 $1-e^{-1}$；确定性 Tr 对普通测试值绝对误差 ≤ $10^{-10}$；事件起点正确，真空退化为表面路径 | 重乘 Tr 或反照率、界面循环、用参数 t 当世界长度 |
| **M5 HG 与多散射** / M4 | HG eval/sample，统一迭代 VolPath，真实体事件 NEE，Russian Roulette；保留各向同性模式 | 相函数归一化和一阶矩；纯散射有限云置于均匀白环境，无吸收、无遮挡时常量辐亮度应保持 | 对 $g=0,\pm0.5,0.877$ 验归一化和均值；无硬截断或深度充分时白环境测试在统计容差内；无 NaN/Inf | HG 正负号、错误余弦、把 Null 当散射、深度不足使高反照率云偏暗 |
| **M6 密度场与 Marching** / M4，可与 M5 分开验证 | DenseGrid、空间变换、三线性查询、固定步长 Tr 与单次散射 Marcher | 常量场、仿射场、负索引、末段裁剪；$\sigma_t(s)=a+bs$ 时 $T=e^{-aD-bD^2/2}$，另测二次场步长收敛 | 小网格内部仿射重建 double 误差 ≤ $10^{-10}$；常量段匹配解析解；光滑二次场减半步长误差呈二阶趋势 | 中心偏半格、单位改变、把单散射和多散射差异误作离散误差 |
| **M7 全局上界跟踪** / M5、M6 | 共用候选过程，Delta 用于自由程，Ratio 用于阴影；先单一安全上界，再接入 VolPath | 非齐次 Poisson thinning 和乘积估计；常量、线性、分块密度板，测试 $M$ 及 $2M$ | 逃逸率与 Tr 均值通过统计门槛；合法上界改变不改期望；故意低估触发诊断；$M=0$ 无候选 | 隐式截断步数、错误处理零区、混用两种权重 |
| **M8 MIS 与可比实验** / M3、M7 | 面灯和适用的连续环境光组合 NEE / BSDF / Phase；保留 NEE-only、延续-only 的可比子场景 | 同端点方向测度、互补权重、Delta 例外；小面灯和大面灯、各向异性与镜面路径 | 在两策略均覆盖的场景中均值一致；太阳仍由 NEE 覆盖；报告多种子方差及耗时，不强求每场都降方差 | 未区分联合与边缘 PDF、重复计数、错把随机 Tr 当 PDF |
| **M9 NanoVDB 与场景对齐** / M6、M7；出对照图用 M8 | 可选 reader、float density、圆盘与椭球界面；手写官方配置；先密度切片和光学厚度，再低分辨率云 | 空间变换、体素过滤、相机手性、光度量；对照 NanoVDB 一阶采样、PBRT 真空和单灯测试 | 核验文件与 grid 元数据；随机点/边缘点密度与库参考在预设浮点容差内；320×180 能独立出图，构图、太阳方向、地面与参考一致 | 数据压缩依赖、重复边界变换、全局上界过松使小图也慢；先用固定 ROI |
| **M10 局部上界** / M7；实云评估需 M9 | MajorantGrid、3D DDA、空区跳过；保留全局模式，扫描 1³、16³、32³、64³ 等配置 | 分段指数过程、插值支撑域；对照暴力分段和全局上界 | 1³ 等价全局；每条线段无漏段/重叠；小网格穷举上界合格，实云无违规；均值不漂移，报告候选数、构建成本与内存 | 邻格遗漏、负方向、平行轴、边角并列、网格成本抵消收益 |
| **M11 多线程与论文实验** / M2、M9、M10 | CPU tile 调度、线程局部 Stats、独占像素、固定样本顺序；生成最终云图与实验表 | Monte Carlo 方差与时间、收敛、误差传播；1/2/4/可用核心数、多种子、同时间与同 spp 两组 | 同构建不同线程数线性像素一致或满足事先声明的舍入容差；无数据竞争；完成 1280×720 独立渲染，给出配置、参考图、误差与实测时间 | 内存带宽、负载不均、WSL 干扰、参考噪声、不可比计时 |

### 8.1 回归与实验协议

1. **解析检查优先。** 对碰撞概率 $p$、样本量 $N$，建议预先采用 $|\hat p-p|\le 4\sqrt{p(1-p)/N}$，并测试多个固定种子。第 2 节 $N=200000$ 时容差约 0.00431，直接查询通过，单叶 BVH 明显失败。对均值使用独立批次标准误；比较两个独立估计时用 $\sqrt{SE_A^2+SE_B^2}$，配对种子则直接对差值估计标准误。零方差项目用确定性容差。统计通过不是无偏性的证明。
2. **把变化拆开。** 先固定相机、介质、光照、路径阶数、滤波、种子组和计时范围；第一组仅比较 Tr 或单散射，第二组在同一 VolPath 内只换 Majorant/跟踪策略，第三组只改线程数。全局与局部上界改变随机数消耗，不要求两张单次图逐像素相同。PBRT 是外部参考，不是只改变一个变量的消融实验。
3. **输出与误差。** 使用相同颜色空间、单位、曝光和裁剪区域的线性 RGB，禁止对 gamma 后 PPM 计算论文误差。$MSE=\sum_{p,c}(I_{pc}-R_{pc})^2/(3WH)$，$RMSE=\sqrt{MSE}$，$PSNR=10\log_{10}(L_{\rm peak}^2/MSE)$。HDR 预先规定统一 $L_{\rm peak}$，不能每张图单独归一化；零误差记为 $+\infty$。另报云区 ROI 与整图，区分 RGB/光谱系统差异和有限 spp 的参考噪声。优先保留同渲染器高 spp 参考及独立 PBRT 参考。
4. **计时与计数。** 记录 Git 版本、数据校验值、编译器/优化、CPU、WSL 配额、线程数、图像尺寸、实际 spp、采样器、seed、深度/RR、上界分辨率。分开加载、建表、纯渲染、写图和端到端墙钟时间；预热后重复至少 5 次，报中位数与离散程度。Samples/s = 实际相机样本数 / 纯渲染秒数；记录峰值 RSS 和网格字节数。
5. **统计口径。** Density Queries 按一次标量场查询计，八个体素访问另计；区分主路径、阴影和预处理。主路径记候选、Null、真实散射、吸收，Ratio 阴影只记候选与查询，不混入真实事件；另报每相机样本和每单位长度成本。若采用加权吸收，明确统计的是“接受的消光事件”还是“非零权重散射”。线程局部计数结束后归并，避免每次密度访问争用全局原子。
6. **研究选题建议。** 首先回答“局部上界减少的密度查询能否抵消 DDA 与建表开销”。把全局上界作为正确性基线，比较等 spp、等时间 RMSE、峰值内存与预处理摊销，再根据数据决定是否值得做自适应划分。没有实测前不宣称任何方案加速。

## 9. M4 均匀参与介质

**2027-01-02 · 项目负责人确认设计，尚未实施或验收。** 基线为 `volumn-cloud-rendering@82967ea`（M3/M3.1 实现 `10d0f98`）。本节细化第 8 节 M4 条目；与第 7.3 节早期草案不同时，以本节、[D06–D13](decisions.md#m4-设计决策)和 [M4 数学契约](math-conventions.md#m4-均匀介质契约)为准。实施顺序为 **M4.1 → M4.2 → M4.3 → M4.4**，按子阶段交付和独立验收。确认总体方向不等于一次性下达全部实现。

### 9.1 职责与依赖

几何只回答“最近的表面或界面在哪里”；介质采样只回答“在到达这个端点以前是否发生消光”。旧 [constant_medium::hit](../volumn-cloud-renderer/media/constant_medium.h#L27) 在求交中消耗随机数。重复访问同一段两次再取最近事件，会把生存概率从 $e^{-\sigma_tD}$ 改为 $e^{-2\sigma_tD}$。M2 修复了单叶双访问，但不能让新介质的物理结果依赖 BVH 遍历次数。**只有确定性边界进入加速结构，随机事件不作为几何叶子。**

复用 [Camera](../volumn-cloud-renderer/camera/camera.h#L59)、[render](../volumn-cloud-renderer/render/render.cpp#L51)、[Sampler](../volumn-cloud-renderer/sampling/sampler.h)、[Film](../volumn-cloud-renderer/render/film.h#L25)、[Integrator 接口](../volumn-cloud-renderer/integrators/integrator.h#L10)、[BSDF](../volumn-cloud-renderer/shading/bsdf.h) 与 [LightSample](../volumn-cloud-renderer/lights/light.h#L13)。保留 Legacy 兼容路径和 M3 真空表面路径作对照，不让不支持介质的入口静默忽略介质。无需升级 C++11、改变相机采样预算或重写几何库。

下图描述 M4.4 的受限验证路径及向 M5 的扩展点。主路径与阴影连接共用确定性分段，不共用随机碰撞结果。

```mermaid
flowchart TD
    A["主射线 + 初始介质"] --> B["查询最近表面、界面或环境"]
    B --> C["以原始 t 裁剪，构造世界距离段"]
    C --> D{"真空或自由程逃逸？"}
    D -->|否| E["真实体事件：乘一次反照率"]
    D -->|是| F{"到达的端点"}
    F -->|纯界面| G["切换介质，推进同一射线的游标"]
    G --> B
    F -->|表面| H["发光判定与 BSDF"]
    F -->|环境| I["按路径权重计天空"]
    E --> J["相函数直连"]
    H -->|连续散射| K["BSDF 直连"]
    J --> L["选灯，构造独立阴影连接"]
    K --> L
    L --> M["逐段解析 Tr；实体阻挡则为 0"]
    H -->|表面延续| B
    E -.->|M5 多次体散射| B
```

### 9.2 接口与状态

以下为职责草案，类名、文件拆分和是否使用包装器由实现者按现有风格选择。M4 只有一种介质和一种相函数，可先用值类型；物理属性不绑定积分器、随机流或未来的跟踪策略。

```cpp
// M4.1：世界长度单位；从原 Ray 的 [t0,t1] 构造。
struct MediumSegment { point3 origin; vec3 unitDirection; double length, time; };
struct MediumProperties { double sigmaT; color3 albedo; };
struct Medium {
    MediumProperties propertiesAt(point3 pWorld) const; // 均匀介质为常量
};
double estimateTr(const Medium&, const MediumSegment&); // 解析值，不用 RNG

// M4.2：空介质指针为真空；未附接口的普通表面继承当前介质。
struct MediumInterface { const Medium *inside, *outside; };
enum class SurfaceKind { MaterialSurface, MediumBoundary };
struct ShadowSegment { Ray ray; double tMax; const Medium* medium; };

// M4.3：距离从段起点量起；Escape 时 distance = length。
struct MediumSample {
    enum class Kind { Escape, Collision } kind;
    double distance;
    color3 weight; // 只含距离/事件权重，已除相应概率
};
MediumSample sampleFreeFlight(const Medium&, const MediumSegment&, Sampler&);
struct PhaseSample { vec3 wi; double value, pdf; }; // 方向延续乘一次 value/pdf
struct PhaseFunction {
    double eval(vec3 wo, vec3 wi) const;
    double pdf(vec3 wo, vec3 wi) const;
    PhaseSample sample(vec3 wo, Sampler&) const;
};
struct MediumInteraction {
    point3 p; vec3 wo; double time;
    const Medium* medium;
    const PhaseFunction* phase;
};
```

- **所有权**：Scene 持有不可变介质资源，介质持有相函数；交互和路径只借用稳定地址。例如用 `shared_ptr<const Medium>` 管理资源，不借用会因容器扩容而失效的元素地址。验证场景复制、移动和原对象析构后的引用有效性。
- **路径状态**：积分器维护射线、当前介质、RGB 吞吐量、真实散射深度及上一个真实顶点的 NEE 覆盖状态，不向基础 Ray 或 Camera 塞入输运逻辑。由场景显式指定相机初始介质；首版要求所有镜头起点在整个快门区间内位于指定一侧。跨界镜头、重叠介质、重合界面与不明确的初始侧不在支持范围内。
- **交点**：在确定性命中记录中显式区分普通表面与纯界面，介质接口可附着于边界；不能以空材质或空 BSDF 作为唯一判据，发光面也可能没有散射。每次成功求交完整写入或清空元数据，防止[列表](../volumn-cloud-renderer/geometry/hittable_list.h#L35)和 [BVH](../volumn-cloud-renderer/geometry/bvh.h#L52) 复用记录时串用上一交点属性。保留原始几何身份用于面灯去重。
- **分段**：主路径按最近几何端点截断自由程。纯界面不折射、不偏移物理段长，保持原射线及快门时间，仅推进查询下界并更新介质。区分物理段起点与排除已处理根的查询下界；兼顾球的开区间和 Quad 的闭区间。切触不换侧，无法前进应诊断，不能用固定参数增量或静默截断掩盖死循环。真实表面继续用 M3.1 校正点及出射侧偏移，但用原始 $t$ 排序和计长。
- **阴影**：扩展 [visibilityTr](../volumn-cloud-renderer/scene/scene.cpp#L53)，明确传入起始介质和连接区间。表面起点按出射侧偏移；体起点直接取事件位置。有限灯排除目标端点，偏移后重新确定有效连接；方向光追踪至无穷远。逐段累积 Tr，普通实体（含玻璃）阻断直线连接，折射交给路径延续。纯界面不阻挡，也不消耗深度、重置 NEE 标记或改变吞吐量。

### 9.3 分阶段实施与独立验收

#### M4.1 介质模型与解析透射率

**首个实施单元。** 在 [media/](../volumn-cloud-renderer/media/) 建立均匀介质属性、从非单位 Ray 区间构造世界距离段的入口及解析 Tr。测试可直接构造射线与介质，不依赖场景、BVH 或积分器。同步处理旧 [sphere_pdf 构造](../volumn-cloud-renderer/sampling/pdf.h#L23)缺定义：提供生产定义，移除[测试桩](../volumn-cloud-renderer/tests/medium_statistics.cpp#L9)，把[预期链接失败流程](../volumn-cloud-renderer/CMakeLists.txt#L43)替换为正常构建、链接并运行的正向测试，保留单叶统计回归与双翻译单元覆盖。修复链接不等于认可旧体事件结构。

**本次不做**：介质界面、Scene 或积分器接线、随机自由程、相函数、CLI 新场景或体积出图。不得为此修改原三册、CUDA 或 M3 求交行为。

| 检查 | 输入与合格条件 |
|---|---|
| 世界距离 | 同一几何段取方向模长 0.125、1、7、11，反向调整参数区间。覆盖非零入口、起点、单位方向、段长、段内点和时间；例如沿 +Z、模长 7、区间 $[1/7,3/7]$，段长为 2。 |
| 解析 Tr | $(\sigma_t,D)=(0,10),(0.5,0),(0.5,2),(1,2),(2,5)$ 分别为 $1,1,e^{-1},e^{-2},e^{-10}$。普通值绝对误差不超过 $10^{-10}$，零长度或零消光严格为 1。另验分段相乘、长度与系数反向缩放、极薄及极厚段。 |
| 边界与异常 | 正消光无限段为 0，零消光无限段为 1；Tr 有限且在 $[0,1]$，无随机消耗。拒绝零方向、非法区间、负或非有限系数、非有限或越界 RGB 反照率；允许合法的正无穷终点。 |
| 兼容性 | 全部正式测试通过，原链接缺陷不再以预期失败或测试桩通过；保留 Cornell 字节回归与 M3 真空测试。报告新测试数，不以旧 18 项为固定总数。 |

交付包括生产接口、正式 CTest、上述数值对照与[实施记录](working_progress.md)。**到此停下，交由 Architect 独立验收。**

#### M4.2 确定性边界与阴影透射率

接入介质所有权、显式内外侧、初始介质、确定性边界遍历与阴影 Tr，仍不抽自由程。若使用 Quad 盒，处理[固定平行阈值](../volumn-cloud-renderer/geometry/quad.h#L105)导致的漏交，至少在新查询路径验证同方向模长 1 与 $10^{-9}$ 的结果一致，不改变 Legacy 基线。加速用的 [AABB 填充](../volumn-cloud-renderer/geometry/aabb.h#L85)不是物理边界厚度。

- 球外射入，半径 $R$、冲击参数 $b<R$ 时弦长 $2\sqrt{R^2-b^2}$；球心出发只走 $R$。单位球、$\sigma_t=0.5$ 时，直径与球心出发分别为 $e^{-1}$、$e^{-0.5}$。另测切触、未命中、靠近界面、刚体实例、时间和非单位方向。
- 两段 $(0.5,2)$、$(0.25,4)$ 之间为真空，累计 Tr 为 $e^{-2}$。有实体挡在灯前为 0，挡在灯后不影响；灯在介质内则只积到灯。检查有限灯、方向光、薄层及同一物体远侧。
- 非歧义射线的列表与 BVH 逐段核对介质身份、顺序、端点及段长，普通 Tr 绝对误差不超过 $10^{-10}$。无重复边界、无漏段、无随机消耗。另验无界面表面继承介质、反射留在原侧、透射按出射方向换侧。

#### M4.3 自由程与各向同性相函数

在 M4.1 的世界距离段上实现指数采样、Escape / Collision 权重、真实事件和各向同性方向采样。M4.2 提供几何裁剪，不能把随机逻辑塞回几何。统计公式见 [M4 数学契约](math-conventions.md#m4-均匀介质契约)。

- $\sigma_t=0.5,D=2$，每组 200,000 次，理论碰撞率 $1-e^{-1}\approx0.632121$，按四倍二项标准误，容差约 0.00431318。固定多个 seed、两种采样器和多种模长；同一随机输入与同一段，直接查询、列表、BVH 的事件应一致。真空和零长度段直接逃逸，不消耗随机数。
- 不能只验碰撞率。对碰撞样本检查 $s/D=0.25,0.5,0.75$ 处的条件 CDF 及条件均距（本例约 0.83604659），按实际碰撞样本数计算标准误。逐事件核对位置、时间和续射线起点。以 $(0.2,0.5,0.8)$ 及全零、全一反照率验证碰撞权重；逃逸始终为白色单位权重。
- 检查相函数球面积分为 1，方向单位长度，求值与采样 PDF 一致，$p/q=1$。多个入射方向下，$\mu=\omega_o\cdot\omega_i$ 的一阶、二阶矩分别为 0、$1/3$，方向分量均值为 0。随机量按预设 4 SE 核对，确定性恒等式用数值容差。

#### M4.4 单次体散射与端到端验证

用受限验证路径连接主段、表面和体积 NEE、独立阴影 Tr 及线性 Film。明确区分零次体散射直达项与恰好一次体散射项；后者只连接光源，不把第二次体散射计入参考。不是完整多散射解。沿用 M3 的方向光、天空、注册面灯分工；纯界面不改变上一次真实顶点的计光状态。

| 场景 | 线性参考与检查目的 |
|---|---|
| 真空退化 | 用 Cornell、Sun、直见面灯、镜面及玻璃对照 M3。加入无衰减纯边界后不改变深度、可见性与计光；随机调用次序相同时逐样本比较。 |
| 纯吸收板 | 单位发光背景，$\alpha=0,\sigma_t=0.5,D=2$，结果为 $e^{-1}$。分别检查解析衰减与随机逃逸均值；重复乘主段 Tr 会错误地得到 $e^{-2}$。 |
| 表面阴影 | 相机段真空，白色 Lambertian 正对积分强度为 $\pi$ 的方向光，仅阴影连接穿过吸收介质。结果为 $e^{-\sigma_tD}$；加不透明遮挡后为 0。 |
| 逆向照明平板 | 沿法线观察，光源在远侧，黑环境，仅统计一次体散射。$L_\delta=4\pi,\sigma_t=0.5,\alpha=0.8,D=2$，每通道为 $0.8e^{-1}\approx0.29430355$。检查反照率与两段衰减；推导见[第 6.1 节](#61-建议固定的数学契约)。 |
| 双灯与方向 | 将上一场景的方向光拆成两盏同向、各半强度的灯，均匀选一盏后均值不变；漏除选灯 PMF 会减半。另在均匀球心固定一次各向同性体事件，保持入射方向不变，将同强度方向光从轴向旋到垂直方向。各方向阴影段等长，直连应相同，不能乘伪表面余弦。 |

普通确定性参考绝对误差不超过 $10^{-10}$；随机辐亮度至少 8 个独立种子批次，预先固定预算，逐通道按批均值的 4 SE 验证。故障注入在临时副本中分别验证：误用 $t$、重复乘主段 Tr 或反照率、遗漏阴影 Tr、纯界面错误重置计光等会被拒绝。统计通过不是无偏性证明。

### 9.4 回归与图像产出

每个子阶段从全新临时目录独立构建 [CPU 目标](../volumn-cloud-renderer/CMakeLists.txt)，运行 GCC Release、Clang Release、GCC Debug ASan/UBSan 的完整 CTest，按[构建指南](../AGENTS.md#构建与验证)和[实验协议](#81-回归与实验协议)记录版本、命令、实际样本量、种子、误差与未覆盖项。明确 LeakSanitizer 是否开启。保留 M3.1 球面自相交和近距离遮挡回归。实现者自测与 Architect 独立验收分开记录。

| 阶段 | 可视化产出（建议，非已生成结果） |
|---|---|
| M4.1 | 主要输出为测试与数值表。可画不同消光系数的 Tr–距离曲线；没有新体积渲染图。 |
| M4.2 | 可用测试射线生成单位球弦长图、透射率灰度图或多层介质遮光图。平行射线正视吸收球，中心最暗，轮廓趋近白色；这是透射率，不是散射亮度。 |
| M4.3 | 可画自由程直方图与理论密度、条件 CDF 对照、球面方向分布。直方图若只统计碰撞，理论曲线也必须按碰撞概率归一化。 |
| M4.4 | 可输出纯吸收球衬棋盘背景、方向光穿过介质投到漫反射地面、黑背景下侧照均匀烟雾球或烟雾盒，以及逆光板的解析 / 采样 / 线性误差图。侧照图展示单次散射，逆光板正视时应近似均匀。 |

图像沿用现有 PPM 显示输出，可另存 PNG 预览。对照图固定相机、光照、曝光和显示映射；误差从线性样本或 Film 计算，不从 PPM 反推。**示意图不能替代解析与统计验收。** HG、完整 VolPath、多重散射与 RR 留到 M5；空间密度变化、Tracking、MIS、NanoVDB / Disney Cloud 分别见 M6–M9。M4 不预设论文创新点或性能结论。

**PBRT-v4 对照**：除[第 6.2 节](#62-pbrt-v4-对照索引)外，核对同一版本的 [MediumInterface](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/base/medium.h#L102)、[GetMedium / MediumInteraction](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/interaction.h#L117)、[HomogeneousMedium](https://github.com/mmp/pbrt-v4/blob/b606ad9939ba076952c99e3a1a3e0a5d10f37fd9/src/pbrt/media.h#L216)。借鉴内外侧、事件与分段职责，不移植光谱概率比、TaggedPointer 或通用 Majorant 回调。
