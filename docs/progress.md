# 项目进度与 Roadmap

**2027-01-02 · [M4.1 独立验收通过](#m41-独立验收)，M4.2 未开始。** 验收对象为 `volumn-cloud-rendering@82967ea` 上的未提交工作区（含新增文件），不是该提交本身。下一单元为 [M4.2：确定性边界与阴影透射率](architecture-review.md#m42-确定性边界与阴影透射率)，待负责人下达。见 [M4 决策](decisions.md#m4-设计决策)及[数学契约](math-conventions.md#m4-均匀介质契约)。

**2026-12-26 · M3 / M3.1 独立验收通过，M4 未开始。** 验收对象是 `volumn-cloud-rendering@d3b95b7` 上的未提交实现；该提交本身只到 M2。M2 实现与验收记录提交为 `9c1dde3`，目录整理单独提交为 `d3b95b7`。M1 实现与记录分别为 `bed76b3`、`34ee771`。

## 新会话从这里开始

先读 [AGENTS.md](../AGENTS.md)、[决策记录](decisions.md)、[M3 最终验收](#m3-最终验收)和[实施进度记录](working_progress.md)。核查 Git 与实际文件，**不要重复初始化**。从 [独立 CMake](../volumn-cloud-renderer/CMakeLists.txt)、[参数入口](../volumn-cloud-renderer/app/main.cpp#L129)、[渲染循环](../volumn-cloud-renderer/render/render.cpp#L51)、[表面积分器](../volumn-cloud-renderer/integrators/surface_path_integrator.cpp#L28) 和 [测试目录](../volumn-cloud-renderer/tests/) 核对实现。注意[数学约定](math-conventions.md#m3-表面光输运约定)中历史版本与现行接口的区别。

## 已完成记录

| 时间 / 阶段 | 产出与证据 | 验证边界 |
|---|---|---|
| Task 01 之前 · 教程三册 | 已有独立的三套 CPU 源码；第三册可渲染带玻璃球和面灯的 Cornell Box，第二册保留多场景及烟雾样例。另有 CUDA 目标。 | 教程完成不表示全部分支正确；CPU 是串行渲染。 |
| 2026-12-23 · Task 01 架构评审 | 已记录 [核心类](architecture-review.md#12-核心类函数和职责)、[像素调用链](architecture-review.md#3-从-main-追到一个像素)、介质分析、风险、接口草案、官方场景参数与阶段验收。 | 检查了 PBRT 源码与场景文本，未读取实际云网格、未渲染 PBRT 参考图。 |
| 2026-12-23 · 构建及回归基线 | 根 CMake Release 四目标均链接；原版 `nextWeek 5` 运行。临时降配 64×64、4 spp、深度 8 的 Cornell Box 两次字节一致，Cornell Smoke 生成完整 PPM。[命令、环境、校验值](architecture-review.md#21-原项目和降配测试) | 原项目注册 0 个 CTest；未运行 GPU 内核。小图由临时编译得到，不代表已有 CLI。 |
| 2026-12-23 · 定向验证 | [探针及结果](architecture-review.md#22-定向探针能出图不代表路径正确) 覆盖自由程、BVH、介质链接、散射起点、AABB、镜头、ODR、图像所有权和输出。 | 已复现不等于已修复；这些临时探针还不是仓库测试套件。 |
| 2026-12-23 · 交接 | 确定新分支、独立目录及复制方式；完成协作指南、决策记录、数学约定和本路线图。 | M0 仅有指引，没有创建分支、目录或修改功能源码。 |

## Task 02 / M0 验收清单

- [x] 从 `main` 建立指定分支；第三册全部 21 个文件初始复制到新目录顶层，记录首次 `diff -qr` 一致的结果。
- [x] 新目录可不依赖 NVCC 单独构建。核实 include 实际指向副本，第三方 stb 只有一处实现，双翻译单元链接通过，旧源码未改。
- [x] 新入口支持宽度、spp、深度和种子；默认保留旧配置。相同工具链与旧随机序列下对照第 2 节 Cornell 小图，核对 16,384 个相机样本、PPM 内容与重复性。
- [x] 注册并运行 CTest，列出测试数、失败和未覆盖项；错误参数非零退出，图像与诊断分流。未换 RNG、未改积分器。
- [x] 统计探针区分直接介质异常、单叶 BVH 缺陷消失和其他偏差；两个探针继承 Sanitizer 配置。链接探针能拒绝编译错误和无关符号。
- [x] 链接探针仅接受无参构造函数未定义，拒绝同名重载单独或同时未定义。

## 已知问题与跟踪阶段

下表指新实现需避免或修复的问题，不要求回改历史快照。完整位置与触发条件见 [评审第 4 节](architecture-review.md#4-介质专项审查) 和 [第 5 节](architecture-review.md#5-质量清单与优先级)。

| 跟踪点 | 现状 | 验证节点 |
|---|---|---|
| 构建隔离 | 第三册头文件跨册引用；双翻译单元链接报 76 条重复定义；根配置强制 CUDA | M0：独立配置、编译、链接与输出回归 |
| 几何与资源 | 新版已修复运动球包围盒、平行 slab、四分之一镜头、纹理拷贝 double-free。共面等距材质选择仍未统一 | M2 通过；重叠面见下方限制 |
| 光照估计 | Legacy 保留混合提议，M3 独立 NEE 已通过；支持静态 Quad、方向光和常量天空，非零 fuzz 仅限 Legacy | M4 扩展阴影透射率；M8 再组合重叠策略 |
| 体事件 | M2 修复单叶双采样，M4.1 补齐生产构造、移除测试桩并改为正向链接测试；旧介质仍在求交中抽样，第二册续射线起点错误属于历史实现 | M4.2–M4.4：边界、自由程、事件权重与输运验证 |
| 实验条件 | 本地 `wdas_cloud/wdas_cloud/` 已有 Disney Cloud 原始及 1/2、1/4、1/8、1/16 分辨率的 VDB 和 Hyperion、Mitsuba 样图（[Git 忽略](../.gitignore#L12)）。仅核对文件清单及说明，未验证网格；未见 [PBRT 场景](architecture-review.md#6-从官方场景反推最小需求)指定的 quarter NanoVDB 或 PBRT 参考图。历史 GPU 耗时不是受控实验 | M9–M11：资产与版本、相机光照对齐、线性参考及公平计时 |

## 持续路线图

保留所有阶段，完成后更新状态并追加日期、版本、验证证据和遗留项，不删除既往成果。下列是建议顺序，不代表已批准执行全部内容。详细前置依赖、测试和风险见 [评审第 8 节](architecture-review.md#8-开发里程碑与验收)。

| 里程碑 | 可交付结果 | 状态 |
|---|---|---|
| Task 01 | 旧项目评审、实测基线与交接文档 | 已完成 |
| M0 / Task 02 | 独立副本、CPU 构建与可复现回归 | 已完成，验收通过 |
| M1 | 分离 Camera、Film、Scene、Integrator 和渲染循环 | 已完成，验收通过 |
| M2 | 显式 Sampler、几何及所有权修复 | 已完成，验收通过 |
| M3 | 表面 BSDF、光源与显式 NEE | M3.1 修复后验收通过 |
| [M4](architecture-review.md#9-m4-均匀参与介质) | 均匀介质、自由程、独立透射率与单次散射验证 | M4.1 已验收通过；M4.2–M4.4 未开始 |
| M5 | HG、体积路径追踪和多重散射 | 未开始 |
| M6 | 稠密标量场、三线性插值与 Ray Marching | 未开始 |
| M7 | 全局 Majorant、Delta / Ratio Tracking | 未开始 |
| M8 | 适用策略间的 MIS 与对照实验 | 未开始 |
| M9 | NanoVDB 接入与 Disney Cloud 小图对齐 | 未开始 |
| M10 | 局部 Majorant Grid 与 3D DDA | 未开始 |
| M11 | 多线程 CPU、完整云图与论文实验 | 未开始 |

## 后续更新记录

历史评审中的源码链接指向当前模块内的对应位置，问题描述和测试结果以当时版本为准。

在此按时间追加：**日期 · 任务 / 版本 · 实际改动 · 验证命令与结果 · 未解决项 / 下一步**。保留失败实验和被替代的结论，注明原因；不把未经复测的推断标为通过。

### M0 首轮验收

**2026-12-23 · Codex 独立复核**。依据 [Task 01 §7.4](architecture-review.md#74-deepseek-实现指引m0)。[DeepSeek 实施记录](working_progress.md) 保存了初次复制时的 `diff -qr` 结果；本次用 reflog 确认从 main 建分支，核实 21 个原文件均在副本顶层（11 个仍逐字节相同）。`git diff main -- src CMakeLists.txt` 为空。根脚本迁移另见实施记录，不属于新 CPU 构建入口。

| 独立检查 | 结果 |
|---|---|
| [独立构建命令](../AGENTS.md#构建与验证)，PATH 限为 `/usr/bin:/bin`，分别指定 GCC 11.4 和 Clang 14 | 两套全新 Release 构建均为 CTest 6/6：4 个常规回归、2 个已知缺陷复现。依赖文件只引用副本和共享 stb；`nm` 确认 stb 实现在单个目标文件中。 |
| [原版小图](architecture-review.md#21-原项目和降配测试) 对比新版 `64 4 8 1` | `cmp` 一致，SHA-256 与原记录相同。P3 共 4,096 像素，3,458 非黑，通道均在 0–255。另用 GCC `--coverage -O0` + gcov 实测 M0 版本 `Camera::getSampleRay` 调用 16,384 次。 |
| CLI 与诊断 | 省略 seed 与显式 1 一致，123 同种子重复一致、124 不同；5 与 4 spp 一致，宽度 4 时默认参数与显式 961 spp、深度 50、seed 1 一致。额外 43 组非法输入均返回 1、stdout 为空、stderr 有用法。未跑默认大图。 |
| GCC Debug + ASan/UBSan | 4 个常规测试及一次地球贴图加载与析构通过。环境不支持 LeakSanitizer，复跑设 `ASAN_OPTIONS=detect_leaks=0`，未验证泄漏。两个外部探针未继承构建参数，见下。原有 [AABB 警告](../volumn-cloud-renderer/geometry/aabb.h#L41) 留至 M2。 |

**给 DeepSeek 的复验要求：仅调整测试和构建，不提前修介质算法。** 原始探针确实复现了两个旧缺陷；以下反例只在临时副本中注入，却也被判为通过。

1. **统计探针**：当时的 C++ 判定 把任一超差标记为已知错误，旧检查脚本 只要求非零和通用标记。原样 200,000 次直接 / 单叶 BVH 为 0.631555 / 0.863925；让单叶只查一次、同时把自由程乘 2 后，两者均为 0.394055，脚本仍返回 0。应先要求直接查询符合 `1-exp(-1)`，仅将 BVH 符合双采样特征 `1-exp(-2)` 的情况判为该已知缺陷，分别按二项标准误设容差。其他偏差、异常退出或缺陷消失均应触发复查。 M2 已将这组预期失败用例替换为[正向统计测试](../volumn-cloud-renderer/tests/medium_statistics.cpp)。
2. **链接探针**：[脚本](../volumn-cloud-renderer/tests/check_medium_link_expected_failure.cmake#L8) 合并编译与链接，只匹配构造函数名。把 [构造声明](../volumn-cloud-renderer/sampling/pdf.h#L23) 临时改成 `= delete` 后，编译已失败，测试仍通过。应先要求编译成功，再验证仅因目标构造函数未定义而链接失败。其他编译或链接错误不得放行。
3. **共用构建配置**：两脚本直接调用编译器；加 `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"` 后统计探针缺 `__asan_*` 符号，链接探针还会掩盖这些额外错误。建议用继承项目参数的 CMake 目标，预期链接失败的目标排除出默认构建。复验时保留正常 Release 6/6，并确认上述反例能使对应测试失败。

### Task 02.1 复验

**2026-12-23 · Codex 独立复验**。按 [DeepSeek 记录](working_progress.md) 的配置在全新目录构建，执行 `ctest --test-dir "$B" -V -j3 --no-tests=error`。GCC 11.4 Release、Clang 14 Release、GCC Debug + ASan/UBSan 均 6/6；只含新目录和已跟踪 stb 的 Ninja 临时工程也为 6/6。四份 Cornell 小图均与首轮原版 `cmp` 一致。两个探针的编译和链接命令均已包含 Sanitizer 参数；本环境仍关闭泄漏检测。此次未改功能源码。

- **已通过**：临时副本中复现首轮错误自由程、仅消除 BVH 双采样、BVH 错用逻辑与，探针依次返回 10、11、12，CTest 均正确失败。构造函数 `= delete`、额外无关未定义函数、构造函数已有定义也均被拒绝。
- **尚未通过**：[链接判定第 38 行](../volumn-cloud-renderer/tests/check_medium_link_expected_failure.cmake#L38) 只检查名字子串。将 [声明](../volumn-cloud-renderer/sampling/pdf.h#L23) 临时换成 `sphere_pdf(int = 0);`，或保留无参声明并另声明及调用未定义的 `sphere_pdf(int)`，链接器分别报告仅缺有参、同时缺两个重载；两次 CTest 都错误返回 0。应逐条提取未定义符号，精确比较完整的 `sphere_pdf::sphere_pdf()`。临时验证精确匹配后，两反例均返回 8，原样仍返回 0。无需修改渲染算法。
- **提交范围**：M0 渲染器共 34 个文件，共享依赖已跟踪。脚本迁移是另一项工作；[忽略规则](../.gitignore#L1) 的 `build/` 也匹配 [迁移后的构建脚本](../script/build/build.sh)。若要提交迁移，应同时核实旧路径删除和新路径入库，避免只提交删除。不要将日志、图片或其他实验目录混入 M0。

### M0 最终验收

**2026-12-23 · Codex 复核通过**。对比上一轮副本，新渲染器仅改动了[链接探针的签名匹配](../volumn-cloud-renderer/tests/check_medium_link_expected_failure.cmake#L38)。在 Ninja 临时副本中分别注入仅缺有参构造、无参与有参同时缺失，CTest 均拒绝并返回 8；恢复原样只缺无参构造时返回 0。

- GCC Release 全新构建、Clang Release 和 GCC Debug + ASan/UBSan 增量复测，执行 `ctest --test-dir "$B" -j3 --output-on-failure --no-tests=error` 均为 6/6（关闭泄漏检测）。GCC Release Cornell 小图与第三册原版逐字节一致。两项已知缺陷测试通过意味着正确识别旧问题，不代表介质已修复。
- [忽略规则](../.gitignore#L1) 现为 `/build/`，三个迁移脚本均可被 Git 收录。验收时 `out/build/` 下另有 115 个未跟踪构建产物；提交时按路径选择，不混入生成文件、日志和实验目录。下一阶段为 M1 职责拆分。

### M1 首轮验收

**2026-12-25 · 有条件通过**。对照 [M1 目标](architecture-review.md#8-开发里程碑与验收) 和 [实施记录](working_progress.md)。[Camera](../volumn-cloud-renderer/camera/camera.h#L59) 已不查询场景、不输出图像；[场景工厂](../volumn-cloud-renderer/scene/scene.cpp#L10)、[递归积分](../volumn-cloud-renderer/integrators/legacy_surface_integrator.cpp#L13)、[渲染循环](../volumn-cloud-renderer/render/render.cpp#L51) 和 [线性 Film](../volumn-cloud-renderer/render/film.h#L25) 已分开。当前直接接收具体的 LegacySurfaceIntegrator 对 M1 足够，不要求提前建立多态体系或实现 M2。

| 独立验证 | 结果 |
|---|---|
| 全新 Ninja 构建，运行 `ctest --test-dir "$B" -j3 --output-on-failure --no-tests=error` | GCC 11.4、Clang 14 的 Release 和 GCC Debug + ASan/UBSan 各 7/7（5 项常规、2 项旧缺陷复现）。关闭泄漏检测；未跑默认大图。7 个拆分相关头文件分别独立编译通过。 |
| 从 `git archive b528a55 volumn-cloud-renderer src/external` 独立构建 M0 | 12 组 CLI 的 PPM 均与 M1 逐字节相同，覆盖省略参数、非平方 spp、深度 1 和多个 seed。基线 `64 4 8 1` 仍为 16,384 条主射线。 |
| 临时副本记录每条主射线的起点、方向、时间、样本线性 RGB 及每像素线性均值 | `64 4 8 1`、`19 10 12 123`、`5 1000 5 0`、`32 9 8 7`（末组两版均改为宽高比 1.6、光圈角 1.5°）。共 49,418 条主射线和 5,122 个像素的记录逐字节相同；各像素实际计数正确。另测 HDR 值在输出后不变、Film 越界和尺寸不匹配均按预期抛异常。 |

**给 DeepSeek 的修复与复验范围**（不换 RNG、不改积分器或原有取整行为）：

1. **P1 · 消除重复采样状态。** [相机初始化](../volumn-cloud-renderer/camera/camera.h#L23) 缓存分层边长与倒数，[render](../volumn-cloud-renderer/render/render.cpp#L59) 比较的是公开的 spp 字段，实际循环却读取缓存。用 4 spp 创建 2×2 相机，复用同一相机只把配置改为 9 spp 会抛异常；同步将相机公开字段改为 9 后检查通过，新的 Film 每像素却只收到 4 个样本。重新初始化才变成 9。现有 CLI 每次新建相机，不触发。建议只在渲染循环按配置计算一次分层边长与倒数，移除相机的 spp 及相关缓存。用同一相机、独立 Film 和常量背景分别渲染请求 4、9、10 spp，逐像素断言 4、9、9，检查线性均值不变。现有 [组件测试](../volumn-cloud-renderer/tests/m1_components_test.cpp#L30) 未实际调用 render。
2. **P2 · 入口处理 Film 分配失败。** [Film 构造](../volumn-cloud-renderer/render/film.h#L14) 需要整图内存，[入口](../volumn-cloud-renderer/app/main.cpp#L86) 未处理异常。实测 `2147483647 1 1 1` 抛 `std::length_error`；限制进程地址空间为 96 MiB 后 `2048 1 1 1` 抛 `std::bad_alloc`，均以 SIGABRT 结束。建议在应用边界捕获并向 stderr 报告尺寸和原因，以正常非零状态退出、stdout 为空。测试应区分正常错误退出和信号中止；不要求硬编码分辨率上限。


### Task 03.1：M1 首轮验收问题修复

**2026-12-25 · DeepSeek 实施记录。** 按 [M1 首轮验收](#m1-首轮验收) 的 P1/P2 修复：移除 Camera 的 spp/分层缓存，改由 `render` 从 `RenderConfig` 计算 legacy 分层网格；入口捕获 Film 容量与分配异常并正常非零退出；新增实际 `render` 采样组件断言和分配失败测试。详见 [DeepSeek 实施记录](working_progress.md#2026-12-25--task-031m1-首轮验收问题修复)。

- Release CTest 8/8 通过（原有 7 项 + `film_allocation_errors_exit_cleanly`）；Debug + ASan/UBSan 8/8（受限地址空间子用例因 ASan shadow memory 冲突跳过）。
- Cornell `64 4 8 1` 基线 SHA-256 保持 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463`；未改 RNG、积分器、未进入 M2。
- `2147483647 1 1 1` 与 96 MiB 限制下 `2048 1 1 1` 均正常退出 1、stdout 为空、stderr 报告尺寸与异常原因；故障注入确认 SIGABRT 会被测试拒绝。

### M1 最终验收

**2026-12-25 · Codex 独立复验通过。** 首轮 P1、P2 均已解决。以下结论针对 M1 职责拆分与兼容性，不表示旧版介质和几何缺陷已修复。

- **采样预算**：[渲染循环](../volumn-cloud-renderer/render/render.cpp#L10) 只从 RenderConfig 计算分层网格。独立探针复用同一台只初始化一次的 5×5 相机，逐次换用空 Film；请求 4、9、10、1、1000、16、4 spp，逐像素实收 4、9、9、1、961、16、4，HDR 常量背景均值不变。0 和 −1 被拒绝且未累积样本。非平方向下取整是保留的 M0 行为。
- **分配失败**：[应用入口](../volumn-cloud-renderer/app/main.cpp#L92) 对超大容量和 96 MiB 地址空间限制下的 2048² 分配失败均返回 1，stdout 为空，stderr 有尺寸和原因。对两个子用例分别注入“打印预期错误后 SIGABRT”，[检查脚本](../volumn-cloud-renderer/tests/check_allocation_errors.cmake#L16) 均正确拒绝。
- **回归**：全新 Ninja 构建，执行 `ctest --test-dir "$B" -j3 -V --no-tests=error`，GCC 11.4 Release、Clang 14 Release、GCC Debug + ASan/UBSan 各 8/8。两套 Release 均执行内存限制测试；Sanitizer 组跳过 96 MiB 子用例，并关闭泄漏检测。未运行默认大图。
- **数值对照**：重跑[首轮](#m1-首轮验收)的 12 组 CLI 和 4 组逐样本对照。PPM、49,418 条主射线的起点、方向、时间和线性 RGB 贡献，以及 5,122 个像素的线性均值均与 M0 逐字节一致。下一阶段是 M2，仍需单独指定开发范围。

### M2 独立验收

**2026-12-25 · 通过。** 对照 [M2 验收标准](architecture-review.md#8-开发里程碑与验收)及[实施记录](working_progress.md#2026-12-25--m2显式-sampler几何与资源所有权)。从 `git archive bed76b3 volumn-cloud-renderer src/external` 重建 M1（8/8）。M2 全新 Ninja 构建，执行 `ctest --test-dir "$B" -j3 -V --no-tests=error`，GCC 11.4 Release、Clang 14 Release 和 GCC Debug ASan/UBSan 均 12/12（11 项正向，1 项复现已知链接错误）。本次独立复验未启用 LeakSanitizer；仅 Sanitizer 组跳过 96 MiB 地址空间限制子用例。

| 独立检查 | 结果 |
|---|---|
| 默认无景深 Cornell，16 组 CLI | 默认与显式 Legacy 对照 M1 均逐字节一致；Stratified 各组重复运行及本机跨编译器 PPM 一致。两模式不能混用同一参考哈希。 |
| [非平方分层](math-conventions.md#m2-采样与几何约定) | 对 N=1…1024 检查全部 524,800 个格子的样本位置。N=2、3、5、10、17、31、97，分别用 4,096 个 seed 估计单位方形上 (x+y)² 的积分，均值距解析值 7/6 不超过 1.61 个估计标准误。 |
| 像素调度与随机流 | 临时探针用 4 个独立 Sampler 并行打乱像素、额外消耗随机数，24²、23 spp、深度 9 的 Stratified 线性结果逐像素与原串行循环完全一致。非生产多线程实现，未测加速。 |
| BVH / 列表 | 仓库 20,000 条通过；另用 45 个运动球（含旋转、平移）和斜 Quad 测 100,000 条非歧义射线，含 ±0 与不同方向长度；35,009 条命中，材质、参数、位置、法线、正反面均一致。 |
| 单叶碰撞 | Legacy seed 42 的 BVH 碰撞率从 M1 的 0.863925 恢复到 0.631555，理论 0.632121。独立探针 seed 257，每模式 250,000 次，方向模长交替 0.125 和 11，直接与单叶逐次吻合指数样本，碰撞率分别 0.631304、0.630508。使用[仅测试用的构造桩](../volumn-cloud-renderer/tests/medium_statistics.cpp#L9)，不代表生产介质可用。 |
| 资源 | ASan/UBSan 下用真实地球 JPEG 做 48 轮加载、失败重载、移动构造、移动赋值及析构，通过。 |

**非阻塞限制**：Legacy 在本机 seed 0、1 的前 10,000 个值一致，不应作为两个独立批次。共面等距反例：两个不同材质的重叠 Quad 加第三个远侧物体，列表与 BVH 在同一 t=1 分别选中 B/A；非歧义验收不受影响。后续若支持重叠表面，需定义稳定的等距优先级。未验证其他 libc、默认大图、完整介质或云数据渲染。

### M2 提交与目录同步

**2026-12-26 · 文档同步。** 已核对 `9c1dde3`（M2 实现与验收记录）和 `d3b95b7`（模块整理），两者均已推送到 `origin/volumn-cloud-rendering`。整理后的 [GCC / Clang Release 回归记录](working_progress.md#2026-12-25--m2-后续整理按模块归档源码)为各 12/12，包含 1 项生产介质链接缺陷复现；7 张渲染图与整理前逐字节一致。这是目录迁移的本地验证，不是新阶段验收。

### M3 首轮验收

**2026-12-26 · 暂不通过。** 对照 [M3 目标](architecture-review.md#8-开发里程碑与验收) 和[实施记录](working_progress.md#2026-12-26--m3表面-bsdf光源与显式-nee)。以下为独立复核结果，不覆盖实现者的本地验证。

#### P1：无遮挡球面误判为自身遮挡

- **最小反例**：仅在原点放半径 1、反照率为 1 的 Lambertian 球，黑色环境。方向光指向光源的方向为 (0,0,−1)，各通道积分强度为 π。用深度 2 的新积分器追踪起点 (0.1,0,−50)、方向 (0,0,1) 的射线。理论每通道为 √(1−0.1²) ≈ 0.9949874371，GCC、Clang Release 均得到 0。仅改为单位常量天空且无直连灯时，白色漫反射球与理想白镜面球也都应返回 1，实测均为 0。
- **原因**：[球面交点](../volumn-cloud-renderer/geometry/sphere.h#L44) 按射线参数重建，误差受求根和相机距离影响。上例交点在球内约 1.10e−13；按 [offsetOrigin](../volumn-cloud-renderer/scene/scene.cpp#L46) 偏移后仍在球内约 8.17e−14，[阴影射线](../volumn-cloud-renderer/scene/scene.cpp#L53) 在 t ≈ 8.20e−14 又命中自己。[BSDF 续射线](../volumn-cloud-renderer/integrators/surface_path_integrator.cpp#L71) 使用同一偏移。不是 NEE 权重错误，也不能靠提高 spp 消除。
- **独立扫描**：令 i=0…9999，起点 (0,0,−D)，方向 normalize((i+0.5)×0.95/10000, 0, D)。所有射线均击中受光面。D=10、20、50 时，错误自遮挡分别为 0、1539、3443 条。仅在临时探针中将命中点投回单位球面并使用修正法线，再调同一可见性查询，三组均为 0 条。这是根因对照，不代表已修改生产代码。
- **返工与复验**：在新路径上对球面交点做几何校正或提供可靠的误差界，使用正确时刻和空间的球心、单位法线与出射侧偏移。让阴影与路径延续共用一致的处理。不要把整个起始物体排除求交（折射需要命中远侧），也不要用大固定 tMin 掩盖错误。增加上述解析反例及扫描回归，并复测玻璃进出、靠近表面的真实阻挡物、原 17 项 CTest 和 Legacy 字节兼容。暂不扩展 M4 或 M8。

#### 已通过的检查与范围

| 检查 | 独立结果 |
|---|---|
| 构建 | 从 d3b95b7 重建 M2 为 12/12。M3 全新 Ninja 构建，执行 `ctest --test-dir "$B" -j3 -V --no-tests=error`，GCC 11.4 Release、Clang 14 Release、GCC Debug ASan/UBSan 均 17/17（16 项正向、1 项已知介质链接缺陷）。关闭泄漏检测；仅 Sanitizer 组跳过地址空间限制子用例。 |
| 兼容性 | 16 组参数 × 两种采样器，默认和显式 Legacy 均与 M2 逐字节一致。NEE 两场景 × 两采样器，宽 54、17 spp、深度 10、seed 895，重复运行和本机跨编译器 PPM 一致。检查了提交候选的四幅 PNG，未重跑全尺寸出图。 |
| BSDF、光源 | 10 组折射率比与入射角组合，各 10 万次，验证 Fresnel 分支质量、Snell、全反射、透射权重。斜置平行四边形灯 10 万次采样与回查 PDF 最大相对差 1.23e−15 以内，无遮挡端点未自遮挡。 |
| 混合照明与计数 | 以接收点正上方高 1、边长 2 面灯的投影因子 F≈0.554126 为基准，加入后方被完全遮挡的高亮面灯、斜向方向光和常量天空。40 万样本对照 ρ⊙[F L面+(1−F)L天+L日/(π√5)]，RGB 偏差均小于 0.28 个标准误。另在面灯前加折射率为 1 的玻璃平面，每深度 40 万样本：深度 2 为黑，深度 3 恢复面灯贡献，误差 1.51 个标准误以内。 |

**非阻塞旧限制**：[Quad 求交](../volumn-cloud-renderer/geometry/quad.h#L109) 对未归一化方向用绝对阈值。正对 z=0 的白色平面、正向强度 π 的方向光，射线从 (0,0,1) 沿 −Z 出发，方向模长 1 与 1e−9 时新积分器分别返回 1 和 0。此为继承的尺度问题，不是本轮球面自遮挡的原因；后续应以方向尺度无关的判据处理。

#### M3 补充验收：2026-12-26

重新从当前工作区构建 GCC Release，二进制与首轮相同，17/17 CTest 通过，P1 仍可复现。以下是补充反例及独立对照实验，不是 M3.1 已落地的记录。

- **单位天空、无其他光源**：沿用首轮 10,000 条射线扫描，令 t=(i+0.5)/10000，横向目标为 0.95t，起点相对球心为 (0,0,−D)。白色漫反射、白镜面深度 2 应为 1；折射率 1 的玻璃球深度 2 应为 0（仍须命中远侧），深度 3 应为 1。D=50 时，原实现前两种各有 3,440 条错误，玻璃深度 3 有 5,156 条错误。再将球心从 (−1,0,0) 线性移至 (1,0,0)，绕 Y 轴旋转 33° 后平移 (0.1,−0.3,0.7)，按同一 t 求世界球心，玻璃深度 3 有 4,671 条错误。
- **隔离副本验证**：在物体空间按射线时间把球面点投回球面，随实例变换传递校正点，仅在新积分器使用校正点和单位法线，Legacy 仍用原命中记录。首轮方向光扫描和以上天空测试均无误判；深度 2 的两组玻璃均未提前逃逸。原有 17 项仍通过。此为可行性验证，具体接口由实现者选择，注意复用命中记录时不能继承上一物体的校正数据。
- **防过度偏移**：从 (0,0,−5) 沿 +Z 看单位球，方向光指向 (1,0,−1) 归一化方向、强度 π√2。在 z=−1−δ 设置仅遮住光线的 Quad，x 范围 [δ/2,3δ/2]，y 范围 [−0.1,0.1]。δ 分别为 1e−4、1e−7、1e−10，原实现与隔离副本均无遮挡返回 1、有遮挡返回 0。正式修复应保留该行为。

### M3 最终验收

**2026-12-26 · M3.1 复验通过，关闭首轮 P1。** [实施记录](working_progress.md#2026-12-26--m31远距离球面自相交修复)与当前源码一致。新积分器请求 [RefineSurface](../volumn-cloud-renderer/integrators/surface_path_integrator.cpp#L35)，球体按快门时刻在物体空间投影，列表、BVH 与刚体包装器传递模式。Legacy 保持 Raw。未增大固定偏移，未排除起始物体。

- 全新 Ninja 构建，运行 `ctest --test-dir "$B" -j3 -V --no-tests=error`，GCC Release、Clang Release、GCC Debug ASan/UBSan 各 18/18（17 项正向，1 项已知介质链接缺陷复现）。未启用 LeakSanitizer；仅 Sanitizer 组跳过 96 MiB 限额子用例。
- 用首轮独立探针重新链接正式实现。最小反例方向光恢复到 √0.99，漫反射和镜面天空均为 1。距离 10、20、50 各 10,000 条方向光扫描均无误遮挡；补充验收中的运动实例、两种玻璃深度及近距离遮挡全部正确。另以独立解析式对照 320² 中心射线的线性结果，66,452 个球面像素最大绝对误差约 2.26e−11，无误差达到 1e−10 的像素。
- 重跑混合照明、折射路径、斜 Quad 的 PDF 与可见性检查，均通过。16 组 CLI × 两种采样器的 Legacy 输出与 M2 逐字节一致。两种 NEE 场景 × 两种采样器的小图重复渲染及本机跨编译器结果一致。
- **接手边界**：首轮记录的 Quad 绝对平行阈值仍为非阻塞旧限制。M3 只验收真空表面输运；[旧介质](../volumn-cloud-renderer/media/constant_medium.h)仍把随机事件放在求交中，[sphere_pdf 构造](../volumn-cloud-renderer/sampling/pdf.h#L23)仍缺生产定义。M4 先设计确定性边界、自由程与独立阴影 Tr，不能将测试桩当生产实现，也不能用重构前的 PPM 哈希代替介质解析验证。

### M4 设计确认与接手基线

**2027-01-02 · 设计确认，不是 M4 验收。** M3/M3.1 在验收后提交为 `10d0f98`，后续 `82967ea` 在新渲染器中仅启用编译命令导出。接手时从全新临时目录完成 GCC 11.4 Release / Ninja 构建，运行 `ctest --test-dir "$B" -j3 --output-on-failure --no-tests=error` 为 18/18，仍含 1 项预期链接失败，旧统计测试仍有构造桩。该次接手检查未重跑 Clang 或 Sanitizer。

项目负责人确认[架构评审第 9 节](architecture-review.md#9-m4-均匀参与介质)。按 M4.1 模型、距离与解析 Tr（含旧链接缺陷收尾）→ M4.2 确定性边界与阴影 Tr → M4.3 自由程与各向同性相函数 → M4.4 受限单次散射验证分别交付。M4.1 不要求新体积图；[图像产出说明](architecture-review.md#94-回归与图像产出)为设计预期，不是已有结果。完整多次散射留到 M5。

### M4.1 独立验收

**2027-01-02 · Architect 独立验收通过，无阻塞项。** 依据 [M4.1 范围](architecture-review.md#m41-介质模型与解析透射率)复核[实施记录](working_progress.md#2027-01-02--m41介质模型与解析透射率)、Git diff 及未跟踪的[介质接口](../volumn-cloud-renderer/media/medium.h)、[实现](../volumn-cloud-renderer/media/medium.cpp)、[距离与属性测试](../volumn-cloud-renderer/tests/m4_medium.cpp)、[Tr 测试](../volumn-cloud-renderer/tests/m4_transmittance.cpp)和[正向链接测试](../volumn-cloud-renderer/tests/medium_link.cpp)。原三册、CUDA、场景、相机、积分器及几何实现未变。新解析接口不依赖几何求交或随机流。

- **构建**：用 `git archive 82967ea volumn-cloud-renderer src/external` 重建 GCC Release 基线，18/18（含旧预期链接失败）。工作区从全新临时目录按实施记录的三套配置运行 Ninja、`cmake --build "$B" --parallel 3` 和 `ctest --test-dir "$B" -j3 -V --output-on-failure --no-tests=error`。GCC 11.4 Release、Clang 14 Release、GCC Debug ASan/UBSan 均 **20/20，全为正向测试**。未启用 LeakSanitizer；仅 Sanitizer 组跳过 96 MiB 地址空间限额子用例。
- **独立解析探针**：三套构建分别链接实际核心库，固定 `mt19937_64` seed 73421，10,000 条斜射线 × 6 个方向缩放（$10^{-250},0.125,1,7,11,10^{250}$），同步反向缩放入口与终点。以 long double 分量平方和、原射线方程及指数函数独立计算参考。每套 60,000 段的最大绝对误差：段长约 $9.70\times10^{-16}$、位置分量 $1.73\times10^{-15}$、Tr $1.23\times10^{-16}$；分段透射率乘积与整段差约 $2.22\times10^{-16}$ 以内。另验时间、参数回算、RGB 系数守恒、Tr 与反照率无关及随机流哨兵。49 个非法输入均拒绝；有限段长溢出抛异常，真空 / 零长 / 无限段特例正确。
- **故障注入**：临时副本中分别注入漏乘方向模长、回算漏入口、用吸收代替消光、光学厚度翻倍、漏真空特判、接受 NaN 反照率、消耗全局随机数、丢快门时间、混淆吸收与散射共 9 项，新增正式测试均正确失败。将[默认构造](../volumn-cloud-renderer/sampling/pdf.h#L23)退回只有声明时，正向链接与旧单叶统计两个翻译单元均能编译，均因缺该构造而链接失败，确认无测试桩兜底。
- **历史回归**：三套构建的 Legacy Cornell `64 4 8 1` 与旧版逐字节一致；两套 Release 的 24 组 Legacy（默认及显式）和 8 组 NEE CLI 输出均与 GCC 基线相同，M3.1 球面扫描误判为 0。另用临时积分器记录每次 Li 与线性 Film 均值，宽 36、请求 13 spp、深度 9、seed 19/857，Cornell Legacy、Cornell NEE、Sun NEE × 两种采样器共 12 组。每套共 152,064 次采样、13,824 个像素，实收 9/13 spp，均有限非负。跨 GCC / Clang 有 80 个分量不同（最大绝对差约 $8.38\times10^{-16}$）；另重建 Clang 基线后确认两套 Release **各自与同编译器的 82967ea 逐字节一致**。

**非阻塞数值限制**：[段长存为 double](../volumn-cloud-renderer/media/medium.cpp#L35)，[参数回算](../volumn-cloud-renderer/media/medium.h#L40)不保证严格复原端点。方向 $(0,0,3)$、区间 $[0,0.05]$ 时，回算末端比原上界大 1 ULP；方向模长为最小正 double、区间 $[0,0.25]$ 时，正段长小于可表示范围，舍入为零。两者不影响规定的解析 Tr 容差。M4.2 应继续用原始几何参数裁剪、推进边界，不能用长度回算重建查询上界。未验收场景介质穿越、自由程、体散射或体积图，也未运行默认大图；旧单叶统计不替代 M4.3。
