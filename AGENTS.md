# myRayTracer · Agent 协作与接手指南

## 新会话先读

1. 先读 [进度与路线图](docs/progress.md)，再用 `git status --short --branch`、`git log -1 --oneline` 核实分支、未提交改动和实际目录。若进度与工作区不同，查清差异再继续，不要重做初始化。
2. 查 [已定决策与候选方案](docs/decisions.md)。涉及算法或数据变换时读 [数学约定](docs/math-conventions.md)。按需查 [Task 01 评审](docs/architecture-review.md)，不用从头重读整篇。
3. 旧版 CPU 入口：[场景构建](src/restOfYourLife/main.cpp#L29) → [像素循环](src/restOfYourLife/camera.h#L48) → [递归积分](src/restOfYourLife/camera.h#L125) → [材质](src/restOfYourLife/material.h#L23) / [方向 PDF](src/restOfYourLife/pdf.h#L11)。体积问题另看 [介质求交](src/restOfYourLife/constant_medium.h#L24) 和 [BVH](src/restOfYourLife/bvh.h#L34)。新目录存在后，先读其中的构建入口和当前实现，用旧版作对照。

## 目标和边界

- 计算机科学与技术毕业设计，暂题《基于 PBRT 的体积云渲染》。在 WSL2 / Linux 上用 C++ 独立实现 CPU、RGB、离线物理渲染器，保留表面渲染，逐步复现 Disney Cloud，并做有误差与时间数据的算法对照。PBRT-v4 是理论、源码参考和外部实验对照，不是要移植的整个工程。
- 始终用中文沟通，专业术语保留英文。Architect Agent 负责架构与算法设计、任务制定、代码审查和独立验收；Implementation Agent（Codex 接替 DeepSeek）负责实现、调试、测试、重构、性能优化和本地验证。项目负责人作技术决策和最终确认。
- 以用户当前明确任务为准；要求评审或写文档时，不顺手修代码、建分支或开始下一阶段。大规模架构调整前说明依据、影响范围和回归方案。
- 实现工作使用 `volumn-cloud-rendering` 分支和仓库根目录 `volumn-cloud-renderer/`，保留指定拼写。仅首次实施 M0 时按 [初始化指引](docs/architecture-review.md#74-deepseek-实现指引m0) 完整复制第三册并核对差异。不要覆盖已有副本；原三册和 CUDA 实验保留为历史基线。
- 保护已有修改、未跟踪文件、图像、日志与实验结果。未经明确要求，不提交、不推送 Git。一次只处理一个明确阶段，长期路线图不是执行授权。

## 构建与验证

以下从仓库根目录运行。旧 [根 CMake](CMakeLists.txt#L3) 为 CPU C++11、CUDA C++17，配置时即需要 CUDA Toolkit / NVCC。用新临时目录，避免覆盖已有构建和图片：

```bash
D=$(mktemp -d)
cmake -S . -B "$D/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$D/build" --parallel 3
"$D/build/nextWeek" 5 > "$D/quad.ppm" 2> "$D/quad.log"
```

无 NVCC 时，可直接运行 `g++ -std=c++11 -O3 -DNDEBUG -Isrc src/restOfYourLife/main.cpp -o "$D/restOfYourLife"`（先设置上面的 `D`）。旧第三册不解析参数，默认图很耗时；快速验证用 [64² 小图命令](docs/architecture-review.md#21-原项目和降配测试)。[build.sh](script/build/build.sh) 会删除原构建目录，[run.sh](script/run/run.sh#L57) 会把日志混入 PPM，验证时直接调用二进制并分流。

**仅在 M0 已提供新 CMake 入口后**，使用下面的独立 CPU 构建路径；以实际新增的目标与测试为准：

```bash
D=$(mktemp -d)
cmake -S volumn-cloud-renderer -B "$D/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$D/build" --parallel 3
ctest --test-dir "$D/build" --output-on-failure --no-tests=error
```

## 代码与验收规范

- 先读实际源码和调用点。优先复用已验证的数学、几何、纹理与投影算法。沿用相邻代码风格；使用 RAII、明确所有权和 const 边界。头文件遵守 ODR，第三方实现宏只在一个翻译单元中定义。避免无必要依赖、模板层次和多端同步重写。
- 数学接口标明空间、单位、方向是否归一化、PDF 的测度与权重是否已除 PDF。说明核心算法的问题、公式与变量、采样概率、偏差及成立条件、验证方法和 PBRT 对照位置。不要把已知旧版缺陷当作新约定。
- 实现修改后尽量实际编译并跑针对性测试。先用解析解或确定性小场景，再做固定种子、多批次统计验证。性能结论须附配置、实测时间和误差；区分“编译成功”“可出图”“物理正确”和“未验证”。
- Implementation Agent 在[实施进度记录](docs/working_progress.md)中按任务追加日期、编号、目标、改动文件、实现要点、验证命令与结果、遗留问题、未覆盖范围和待验收事项。保留 DeepSeek 的历史记录，区分本地验证与独立验收。
- Architect Agent 维护本指南、架构评审、决策、数学约定和[进度与验收记录](docs/progress.md)。未经用户明确要求，Implementation Agent 不修改这些文档或自行宣布正式验收通过。决策有变更时记录原因与替代关系；数学约定变更时标注适用版本。不要用最新计划覆盖历史评审。
