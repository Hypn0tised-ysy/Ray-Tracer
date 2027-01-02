# 实施进度记录（Working Progress）

本文件由 Implementation Agent 维护，记录实现过程与本地验证证据。M0 至 Task 03.1 由 DeepSeek 实施，后续由 Codex 接手并在文末追加。总体路线图与独立验收见 [progress.md](progress.md)，历史设计依据见 [architecture-review.md](architecture-review.md)。

## 2026-12-23 · M0 Step 1：创建开发分支

- 从 `main` 创建并切换到 `volumn-cloud-rendering`：

```bash
git switch -c volumn-cloud-rendering main
```

- 结果：当前分支为 `volumn-cloud-rendering`，原有未跟踪文件保持不变；未提交、未推送。

## 2026-12-23 · M0 Step 2：完整复制第三册

- 确认当前分支为 `volumn-cloud-rendering`，且 `volumn-cloud-renderer/` 尚不存在。
- 在仓库根目录原样复制 `src/restOfYourLife/` 到 `volumn-cloud-renderer/`，未移动、未删减、未修改原第三册源码：

```bash
mkdir volumn-cloud-renderer
cp -a src/restOfYourLife/. volumn-cloud-renderer/
diff -qr src/restOfYourLife/ volumn-cloud-renderer/
```

- 验证结果：
  - `diff -qr` 无输出，退出码为 0；
  - 源目录 21 个文件，副本 21 个文件；
  - 副本顶层包含 `main.cpp` 及第三册全部头文件；
  - 未覆盖已有副本，原三册和 CUDA 源码未改动。

## 2026-12-23 · 主目录整理

在不删除内容的前提下整理仓库根目录：

- 日志：`render_time_consumed`、`render_time_consumed.log`、`rest.log`、`time_consumed.log` → `log/`
- 脚本：按功能拆入 `script/`
  - `build.sh` → `script/build/build.sh`
  - `run.sh` → `script/run/run.sh`
  - `cuda_toolkit_update.sh` → `script/cuda/cuda_toolkit_update.sh`
- 历史渲染图：`output.ppm` → `images/restOfYourLife/output.ppm`
- 笔记：`命令.md`、`踩坑记录.md` → `docs/`
- 同步更新 `AGENTS.md`、`docs/architecture-review.md`、`docs/命令.md` 和脚本帮助文本中的旧路径引用。

## 2026-12-23 · M0 Step 3：CPU-only 构建、ODR 清理、参数入口与 CTest

### 实现内容

- 新增 [volumn-cloud-renderer/CMakeLists.txt](../volumn-cloud-renderer/CMakeLists.txt)，使用 C++11、独立 CPU 构建，不依赖 NVCC；旧根工程与旧源码未改动。
- 新增 `volume_cloud_core` 静态库，承载 `core_statics.cpp` 与 `stb_image_impl.cpp`；`stb_image` 实现仅在 `stb_image_impl.cpp` 中编译一次。
- 修正副本的跨目录 include：
  - `hittable_list.h`：`nextWeek/common.h`、`nextWeek/vec3.h` → 本目录头文件；
  - `sphere.h`：`nextWeek/common.h`、`restOfYourLife/orthonormalbasis.h` → 本目录头文件；
  - `rtw_image.h`：改为 `#include "stb_image.h"`，由 CMake 引入 `src/external/`；析构释放改用 `std::free`，避免 `STBI_FREE` 仅存在于实现段的问题。
- 清理头文件 ODR 问题：
  - 将 `common.h`、`interval.h`、`aabb.h`、`color.h`、`vec3.h`、`camera.h` 中头文件内定义的自由函数标记为 `inline`；
  - 将 `interval::Empty/Universe` 与 `aabb::Empty_bbox/Universe_bbox` 的唯一定义移入 `core_statics.cpp`，并保持同一翻译单元内的初始化顺序。
- 新入口 `volumn-cloud-renderer` 支持可选参数：

```text
volumn-cloud-renderer [width [spp [max_depth [seed]]]]
默认：width=600, spp=1000, max_depth=50, seed=1
```

  - 默认值与旧第三册一致；默认种子对应 `srand(1)`，保持原随机序列。
  - 非法参数输出 usage 到 stderr 并返回非零；图像写 stdout，进度诊断写 stderr。
  - 保持原相机、求交、分层顺序、`std::rand` 调用次序和输出公式；未更换 RNG、未修改积分器或体积算法。
- 注册 6 个 CTest 测试：
  1. `odr_dual_tu_link`：两个翻译单元包含全部核心头并链接运行；
  2. `cornell_64x64_4spp_depth8_regression`：64×64、4 spp、深度 8、seed 1，校验 PPM 头部、4096 个像素行与 SHA-256；
  3. `same_seed_repeatable`：同 seed 两次字节一致，不同 seed 输出不同；
  4. `invalid_arguments_nonzero_exit`：多组非法参数非零退出、stdout 为空、stderr 含 usage；
  5. `expected_fail_medium_link`：独立编译链接介质探针，确认因未定义 `sphere_pdf::sphere_pdf()` 链接失败；
  6. `expected_fail_medium_statistics`：独立编译运行单叶 BVH 碰撞率探针，确认单叶 BVH 改变自由程分布；当前实测直接介质 `0.631555`、单叶 BVH `0.863925`，理论 `0.632121`，容差 `0.004313`。

### 验证命令与结果

```bash
D=$(mktemp -d)
cmake -S volumn-cloud-renderer -B "$D/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$D/build" --parallel 3
ctest --test-dir "$D/build" --output-on-failure --no-tests=error
```

- 全新临时目录配置、编译、链接成功。
- CTest：6/6 测试通过，其中 4 个常规回归通过，2 个带 `known-defect;expected-failure` 标签的预期失败探针通过（脚本确认复现的是具体已知缺陷，不会把任意编译错误当成预期结果）。
- 64×64、4 spp、深度 8、seed 1 的 PPM SHA-256 为 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463`，与原版基线一致；实际相机样本数 64×64×4 = 16,384。
- `git diff --stat -- src/restOfYourLife src/nextWeek src/inOneWeekend src/cuda_restOfYourLife CMakeLists.txt` 无输出，确认旧源码未改。
- 编译器仍有既有 `aabb::get_axis_interval` 返回临时对象引用警告；该几何缺陷按计划留给 M2，未在 M0 修复。
- 未覆盖：默认 600×600、1000 spp 大图未运行；未运行 ASan/UBSan；M1 及后续的几何、光照、介质接口与体积算法问题未改动。

## 2026-12-23 · Task 02.1：M0 首轮验收问题修复

依据 `docs/progress.md` 的「M0 首轮验收」与复验要求，只修改测试和构建配置，未修改渲染算法、未修复介质算法缺陷、未进入 M1。

### 修复内容

1. **统计探针分别判定直接介质与 BVH**
   - [expected_fail_medium_statistics.cpp](https://github.com/Hypn0tised-ysy/Ray-Tracer/blob/34ee77101df1fd1430e7147f390534463496e659/volumn-cloud-renderer/tests/expected_fail_medium_statistics.cpp) 单独测量直接介质与单叶 BVH 的碰撞率。
   - 直接介质必须符合单次散射 `1-exp(-1)`，使用对应二项标准误容差 `4*sqrt(p(1-p)/N)`；否则返回非预期错误。
   - 仅当单叶 BVH 符合双采样特征 `1-exp(-2)`（使用其自身二项标准误容差）时才判定为已知缺陷并返回专用退出码 `42`。
   - 单叶 BVH 符合 `1-exp(-1)` 时判定缺陷已消失并返回 `11`；匹配两者之外的分布返回 `12`。
   - 脚本仅在退出码精确为 `42` 且输出含 `KNOWN_DEFECT:` 时通过，其他退出码、异常或缺陷消失均使测试失败。

2. **链接探针严格区分编译失败与预期链接失败**
   - [check_medium_link_expected_failure.cmake](../volumn-cloud-renderer/tests/check_medium_link_expected_failure.cmake) 先构建对象目标，要求编译成功；编译失败直接报错。
   - 再构建链接目标，要求链接失败；解析全部链接输出，只允许出现 `sphere_pdf::sphere_pdf()` 的未定义引用。
   - 额外未定义符号、多重定义、找不到文件/库、`relocation truncated` 或其他 `error:` 均判失败；缺少目标符号也判失败。

3. **探针继承 CMake 编译、链接与 Sanitizer 配置**
   - CMake 新增 `medium_link_probe_object`、`medium_link_probe`、`medium_statistics_probe` 目标，全部使用 `EXCLUDE_FROM_ALL`，不参与默认构建。
   - 两个测试脚本通过 `cmake --build` 构建对应目标，自动继承工程 `CMAKE_CXX_FLAGS`、链接参数和 Sanitizer 配置。
   - 统计探针仍在测试源内保留 `sphere_pdf::sphere_pdf()` 的测试专用桩，以隔离已有的链接缺陷并运行碰撞统计。

### 验证结果

**Release 构建与 CTest**

```bash
D=$(mktemp -d)
cmake -S volumn-cloud-renderer -B "$D/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$D/build" --parallel 3
ctest --test-dir "$D/build" --output-on-failure --no-tests=error
```

- 6/6 通过：4 个常规回归 + 2 个已知缺陷预期失败探针。
- Cornell 64×64、4 spp、深度 8、seed 1 的 SHA-256 仍为 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463`。
- 统计探针输出：
  - `direct_rate=0.631555`，`expected_single=0.632121`，`tolerance_single=0.00431318`，`matches_single=yes`；
  - `bvh_rate=0.863925`，`matches_single=no`，`expected_double=0.864665`，`tolerance_double=0.00305967`，`matches_double=yes`；
  - 退出码 `42`，判定为预期已知缺陷。
- 链接探针先编译成功，再因唯一未定义符号 `sphere_pdf::sphere_pdf()` 链接失败。

**Debug + ASan/UBSan**

```bash
cmake -S volumn-cloud-renderer -B "$D/build" -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build "$D/build" --parallel 3
ASAN_OPTIONS=detect_leaks=0 ctest --test-dir "$D/build" --output-on-failure --no-tests=error
```

- 6/6 通过；环境不支持 LeakSanitizer，按首轮验收同样关闭泄漏检测，未验证泄漏。
- 核实探针 `flags.make` 与 `link.txt` 均含 `-fsanitize=address,undefined -fno-omit-frame-pointer`。

### 故障注入验证（均在临时副本中注入）

| 注入 | 预期 | 实际 |
|---|---|---|
| `pdf.h` 中 `sphere_pdf();` 改为 `sphere_pdf() = delete;` | 链接探针应因编译失败而测试失败 | CTest 返回非零，输出 `The medium link probe failed to compile; only linking may fail.` |
| 链接探针增加额外未定义函数调用 | 应拒绝额外未定义符号 | CTest 返回非零，输出 `Unexpected undefined symbol` 并指出注入符号 |
| 单叶 BVH 只查一次且 `constant_medium` 自由程乘 2 | 直接介质与 BVH 均约 `0.394055`，非预期，测试应失败 | CTest 返回非零，探针返回 `10`，输出 `UNEXPECTED: direct medium collision rate does not match 1-exp(-1)` |
| 仅让单叶 BVH 只查一次（缺陷消失） | 应触发复查而非通过 | CTest 返回非零，探针返回 `11`，输出 `DEFECT_RESOLVED` |

### 变更边界

- 仅修改 `volumn-cloud-renderer/CMakeLists.txt`、两个预期失败探针测试源/脚本；渲染器源码、`bvh.h`、`constant_medium.h`、`pdf.h` 等算法文件均未在本任务中修改。
- 未提交、未推送 Git。

## 2026-12-23 · M0 复验最后修正

### 精确符号匹配

- [check_medium_link_expected_failure.cmake](../volumn-cloud-renderer/tests/check_medium_link_expected_failure.cmake) 第 38 行由宽泛子串 `sphere_pdf::sphere_pdf` 改为精确匹配完整无参构造签名：
  ``^.*undefined reference to `sphere_pdf::sphere_pdf\(\)'$``
- 该匹配要求链接错误行恰好以 `sphere_pdf::sphere_pdf()'` 结束，不再接受 `sphere_pdf::sphere_pdf(int)`、`sphere_pdf::sphere_pdf(double)` 等其他重载或带额外修饰的符号。

### 重载缺失故障注入（临时副本）

| 注入 | 预期 | 实际 |
|---|---|---|
| 在 `pdf.h` 声明 `sphere_pdf(int);`，并把探针改为只实例化 `std::make_shared<sphere_pdf>(0)`，使仅缺失有参构造函数 | 应判定为非预期未定义符号 | CTest 返回非零，输出 `Unexpected undefined symbol`，指明 `sphere_pdf::sphere_pdf(int)` |
| 同时声明无参与有参构造函数，让探针同时引用 `sphere_pdf()` 和 `sphere_pdf(0)` | 应拒绝包含第二个重载的链接错误 | CTest 返回非零，输出 `Unexpected undefined symbol`，链接输出同时含 `sphere_pdf::sphere_pdf()` 与 `sphere_pdf::sphere_pdf(int)` |

### .gitignore 与 Git 暂存范围

- 原 `.gitignore` 的 `build/` 会匹配任意深度目录，导致迁移后的 `script/build/build.sh` 被误忽略；已改为仅忽略仓库根目录 `/build/`。
- `git check-ignore -v script/build/build.sh script/run/run.sh script/cuda/cuda_toolkit_update.sh` 无输出（退出码 1），三个脚本均不再被忽略；`git status --short --untracked-files=all -- script` 列出全部三个迁移脚本。
- 检查 `git diff --cached --name-status`：暂存区为空，未混入历史渲染图片、日志或其他实验目录。未执行任何 Git 提交或推送。

### 最终验证

- 全新临时目录 Release 构建与 CTest：6/6 通过，Cornell 回归哈希保持不变。
- 本轮仅修改链接探针脚本与 `.gitignore`，未修改渲染算法、未进入 M1。

## 2026-12-25 · M1 职责拆分

依据 [架构评审第 8 节](architecture-review.md#8-开发里程碑与验收) 的 M1 验收要求，在 `volumn-cloud-renderer/` 内拆分渲染职责；本轮未更换 RNG、未修改材质/积分算法、未进入 M2。

### 实现内容

- 新增 [render_config.h](../volumn-cloud-renderer/render/render_config.h)、[camera_sample.h](../volumn-cloud-renderer/camera/camera_sample.h)，将渲染参数与相机样本从 Camera/入口中独立出来。`CameraSample` 的 `filmX/filmY` 相对 (0,0) 像素中心，保留 `lensU/lensV/time`。
- 新增 [film.h](../volumn-cloud-renderer/render/film.h)：`Film` 按像素累积线性辐亮度，提供 `addSample`、`mean`（不做 gamma，未采样像素返回黑色）、`sampleCount` 与 `writePPM`（通过原有 `write_color` 编码到显示空间）。PPM 头部和像素输出格式与原实现一致。
- 新增 [scene.h](../volumn-cloud-renderer/scene/scene.h) / [scene.cpp](../volumn-cloud-renderer/scene/scene.cpp)：将 Cornell Box 的 world、lights 与相机工厂从 `main.cpp` 原顺序搬移；保留 world 中带 `diffuse_light` 的灯 quad 和 lights 中带空材质的灯 quad 两套对象。`Scene` 独立保存 `background`。
- 新增 [legacy_surface_integrator.h](../volumn-cloud-renderer/integrators/legacy_surface_integrator.h) / [legacy_surface_integrator.cpp](../volumn-cloud-renderer/integrators/legacy_surface_integrator.cpp)：原 `Camera::ray_color` / `scattered_color` 迁移为 `LegacySurfaceIntegrator::Li`，保留 `record.material->emitted`、`Scatter`、`skip_pdf`、`hittable_pdf`、`mixture_pdf`、`generate`、`value`、`Scatter_pdf` 的调用次序和深度边界（`depth <= 0` 返回黑色）。
- 新增 [render.h](../volumn-cloud-renderer/render/render.h) / [render.cpp](../volumn-cloud-renderer/render/render.cpp)：提取渲染循环与 legacy CameraSample 生成。样本次序保持为分层 x、分层 y、可选 defocus disk 拒绝采样、time；`std::srand(config.seed)` 在渲染开始时调用；逐像素逐样本写入 Film，结束时由 Film 输出 PPM。
- 修改 [camera.h](../volumn-cloud-renderer/camera/camera.h)：移除 world/lights 依赖、输出流、渲染函数及 `ray_color/scattered_color` 等积分逻辑，只保留相机初始化、采样网格信息与纯几何 `generateRay(CameraSample)`；移除不再使用的旧背景辅助函数。`initialize()` 改为 public 供场景工厂和组件测试调用，并增加宽高/分层 grid/倒数平方根等只读查询。
- 修改 [main.cpp](../volumn-cloud-renderer/app/main.cpp)：参数解析改用 `RenderConfig`，场景和相机构造后调用 `render`，最后 `film.writePPM(std::cout)`；非法参数仍返回 1，stdout 为空，stderr 输出用法。
- 修改 [CMakeLists.txt](../volumn-cloud-renderer/CMakeLists.txt) 与 [odr_headers.h](../volumn-cloud-renderer/tests/odr_headers.h)，将新增源文件加入 `volume_cloud_core`，增加 M1 组件测试目标与 ODR 头文件覆盖。
- 新增 [m1_components_test.cpp](../volumn-cloud-renderer/tests/m1_components_test.cpp)：检查 Film 线性均值与显示编码、未采样像素、Camera 主射线/镜头射线/时间传递，以及 `LegacySurfaceIntegrator` 的背景和深度 0 边界。

### 验证命令与结果

在全新临时目录执行 Release 配置、构建和 CTest；清理 Camera 死代码后增量重建复测：

```bash
D=$(mktemp -d)
cmake -S volumn-cloud-renderer -B "$D/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$D/build" --parallel 3
ctest --test-dir "$D/build" --output-on-failure --no-tests=error
```

- 7/7 测试通过：原有 6 项（ODR、Cornell 回归、同 seed 重复性、非法参数、两个已知缺陷探针）加新增 `m1_film_camera_integrator_contract`。
- 单独运行 `volumn-cloud-renderer 64 4 8 1` 的 PPM SHA-256 为 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463`，与 M0 基线一致。
- 仍有既有 `aabb::get_axis_interval` 返回临时对象引用警告，按计划留至 M2；未修改几何、材质、介质或 RNG。
- 本轮未运行默认 600×600 / 1000 spp 大图，未运行 ASan/UBSan；已保留旧算法缺陷与预期失败探针的原有行为。

### 工作区备注

- `.gitignore` 保留此前本地未提交的 `/docs/毕业设计/` 与 `/wdas_cloud/` 忽略规则，防止毕业设计目录和云数据目录进入版本控制；该项不属于 M1 渲染源码改动。
- 未执行 Git 提交或推送。

## 2026-12-25 · Task 03.1：M1 首轮验收问题修复

依据 [M1 首轮验收](progress.md#m1-首轮验收) 的 P1/P2 要求修复；本轮不换 RNG、不修改积分算法、不进入 M2。

### 实现内容

1. **消除 Camera 的重复采样状态**
   - [camera.h](../volumn-cloud-renderer/camera/camera.h)：移除 `sample_per_pixel`、`sqrt_spp` / `reciprocal_sqrt_spp` 缓存以及 `stratifiedGridSize` / `reciprocalSqrtSpp` 查询接口；`initialize()` 只初始化和相机相关的几何参数。
   - [scene.cpp](../volumn-cloud-renderer/scene/scene.cpp)：构造 Cornell 相机时不再写入相机 spp。
   - [render.cpp](../volumn-cloud-renderer/render/render.cpp)：`RenderConfig` 成为唯一采样预算来源；在渲染循环前按 `int(std::sqrt(config.sample_per_pixel))` 和 `1.0 / sqrt_spp` 计算 legacy 分层网格，并将倒数传入 `sampleLegacyCamera`。随机数调用次序（x 分层随机、y 分层随机、可选 defocus disk、time）及平方取整行为保持不变，并校验 `sample_per_pixel` 为正。
   - [m1_components_test.cpp](../volumn-cloud-renderer/tests/m1_components_test.cpp)：复用同一个 `Camera`，每次构造独立 `Film`，对常量背景分别以 `RenderConfig` 请求 4、9、10 spp 实际调用 `render`；逐像素验证样本数为 4、9、9，线性均值保持背景值。
2. **Film 分配失败入口处理**
   - [main.cpp](../volumn-cloud-renderer/app/main.cpp)：在应用程序入口捕获 `std::bad_alloc` 与 `std::length_error`，向 stderr 报告请求尺寸与异常原因（含 `.what()`），返回正常非零退出码 1，stdout 保持为空，不再触发 SIGABRT。
   - 新增 [check_allocation_errors.cmake](../volumn-cloud-renderer/tests/check_allocation_errors.cmake) / [run_with_address_limit.sh](../volumn-cloud-renderer/tests/run_with_address_limit.sh)，注册 CTest `film_allocation_errors_exit_cleanly`：验证 `2147483647 1 1 1` 的非法容量和 96 MiB `RLIMIT_AS` 下 `2048 1 1 1` 的内存分配失败均为正常整数非零退出、stdout 为空且 stderr 含尺寸和原因；通过 CMake 调整结果字符串拒绝 `Subprocess aborted` 等信号中止。
   - [CMakeLists.txt](../volumn-cloud-renderer/CMakeLists.txt) 检测 Sanitizer 编译参数：Sanitizer 构建中 ASan shadow memory 与 `RLIMIT_AS=96MiB` 冲突，故跳过地址空间受限子用例但仍执行非法容量子用例；普通 Release 完整执行两个子用例。

### 验证命令与结果

```bash
D=$(mktemp -d)
cmake -S volumn-cloud-renderer -B "$D/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$D/build" --parallel 3
ctest --test-dir "$D/build" --output-on-failure --no-tests=error
```

- Release：**8/8** CTest 通过（原有 7 项 + 新增 `film_allocation_errors_exit_cleanly`）。
- Debug + ASan/UBSan（`ASAN_OPTIONS=detect_leaks=0`）：**8/8** 通过（受限地址空间子用例按上述原因跳过，非法容量及原有测试全部执行）。
- Clang 14 Release：**8/8** 通过（仅有既有 AABB 与 `quad::random` override 警告）。
- Cornell `64 4 8 1` PPM SHA-256 仍为 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463`。
- 错误输出实测：
  - `2147483647 1 1 1` → 退出码 1，stdout 0 字节，stderr：`Error: invalid film capacity for 2147483647x2147483647: std::length_error (cannot create std::vector larger than max_size())`；
  - 96 MiB 地址空间限制下 `2048 1 1 1` → 退出码 1，stdout 0 字节，stderr：`Error: unable to allocate film for 2048x2048: std::bad_alloc (std::bad_alloc)`。
- 故障注入：用打印预期错误信息后执行 `kill -ABRT` 的假渲染器运行分配失败测试脚本，脚本以 `ended abnormally with result 'Subprocess aborted'` 失败，确认会区分正常非零退出与异常中止。
- 既有 `aabb::get_axis_interval` 警告保留至 M2；未运行默认大图、未提交或推送 Git。

## 下一步（DeepSeek 交接时）

Task 03.1 修复已完成并本地验证，等待 M1 复验确认后再进入 M2（显式 Sampler、几何与所有权修复）。

## 2026-12-25 · Implementation Agent 交接

[M1 最终验收](progress.md#m1-最终验收)已通过，上述等待复验状态已结束。M1 实现提交为 `bed76b3`，实施与验收记录提交为 `34ee771`。本次仅同步文档，未改动渲染器或重跑测试。M2 未开始，等待 Architect Agent 制定具体任务并由项目负责人下达。

## 2026-12-25 · M2：显式 Sampler、几何与资源所有权

**状态：实现完成并通过本地验证，待 Architect Agent 独立验收。** 基于 `volumn-cloud-rendering@34ee771`，按项目负责人指令及[架构评审 M2 条目](architecture-review.md#8-开发里程碑与验收)实施。没有另行指定 RNG 或非平方 spp 策略，下述选择是本次实现，不代表修改架构决策。未提交、未推送。

### 实现范围与数学约定

以下源码路径相对 [volumn-cloud-renderer/](../volumn-cloud-renderer/)。

- **随机流**：[sampler.h](../volumn-cloud-renderer/sampling/sampler.h)、[sampling.h](../volumn-cloud-renderer/sampling/sampling.h)、`common.h`、`vec3.h`。移除渲染器对全局 rand/srand 的调用。Legacy 使用每实例 128 字节 glibc random_r 状态，保留 M1 串行消耗顺序；结构内有自引用指针，禁止复制和移动。Stratified 使用 SplitMix64，按 seed、像素 (x,y) 和样本编号重新定位，后续维度顺序消费；不声称子流数学独立。高 53 位映射到 [0,1)，取对数用 (0,1)；新模式离散索引拒绝不足整组的余数区间，Legacy 保留旧映射。
- **相机与预算**：[render.cpp](../volumn-cloud-renderer/render/render.cpp)、`render.h`、`render_config.h`、`main.cpp`。CLI 在原位置参数后可追加 `--sampler legacy|stratified`。默认 Legacy 保留平方截断与旧运算顺序；Stratified 精确采 N 次。令行数为 floor(sqrt(N))，各行列数相差至多 1；C 列的行高为 C/N、格宽为 1/C，故每格面积为 1/N，格内均匀抖动、等权平均，无缺格。仅对 film 位置分层；两种模式的镜头均改为单位圆盘 r=sqrt(u)、θ=2πv，面积 PDF 为 1/π，修正旧景深偏差。相机仍只负责投影。stderr 报告模式和请求/实际 spp，stdout 仍仅为 PPM。
- **调用链**：`legacy_surface_integrator.{h,cpp}`、`material.h`、`pdf.h`、`hittable.h`、`hittable_list.h`、`quad.h`、`sphere.h`、`texture.h`、`perlin.h`、`constant_medium.h`。路径流按引用传给散射和方向生成；程序纹理在构造时使用调用者提供的场景流。空灯列表不参与混合，只按材质方向 PDF 采样并除以该密度；非空时仍按完整 1:1 混合密度计权，没有引入 NEE。旧介质探针只借用外部流，调用者须保证其生命周期；未实现 M4 介质接口。
- **几何**：[aabb.h](../volumn-cloud-renderer/geometry/aabb.h)、[bvh.h](../volumn-cloud-renderer/geometry/bvh.h)、`sphere.h`、`hittable_list.h`。运动球合并两个时刻的完整包围盒；slab 对 ±0 显式判断闭区间内外，其余分量按原始射线参数直接相除，不归一化方向。非法轴抛异常；空盒、空树不命中，清空列表同时重置包围盒。单叶只查询一次，避免对同一介质重复抽自由程。
- **资源**：[rtw_image.h](../volumn-cloud-renderer/io/rtw_image.h)。禁拷贝、可移动。stb 浮点缓冲由带 stbi_image_free 的临时所有者管理，字节转换完成后才替换图像；失败保留原图，移出对象查询为空。使用 size_t 检查大小与计算偏移。
- **参考位置**：PBRT-v4 [§8.5 分层采样](https://www.pbr-book.org/4ed/Sampling_and_Reconstruction/Stratified_Sampler)、[采样器源码 StartPixelSample](https://github.com/mmp/pbrt-v4/blob/master/src/pbrt/samplers.h)、[圆盘采样](https://www.pbr-book.org/4ed/Sampling_Algorithms/Sampling_Multidimensional_Functions)、[slab 与 NaN](https://www.pbr-book.org/4ed/Shapes/Basic_Shape_Interface)、[BVH 叶遍历](https://www.pbr-book.org/4ed/Primitives_and_Intersection_Acceleration/Bounding_Volume_Hierarchies)。本实现的随机流与非方形格划分并非 PBRT 序列复刻。

### 测试变更与复现

[CMakeLists.txt](../volumn-cloud-renderer/CMakeLists.txt) 与 [tests/](../volumn-cloud-renderer/tests/)：新增 `m2_sampling.cpp`、`m2_geometry.cpp`、`m2_image.cpp`、`test_check.h`，调整 `m1_components_test.cpp`、`odr_headers.h`、`check_invalid_args.cmake`、`check_repeatable.cmake`、`expected_fail_medium_link.cpp`。将历史 `expected_fail_medium_statistics.cpp` 和 `check_medium_statistics_expected_failure.cmake` 的预期失败流程替换为直接运行的[正向统计测试](../volumn-cloud-renderer/tests/medium_statistics.cpp)（旧文件见提交 `34ee771`）。仅此测试定义 sphere_pdf 构造桩，独立链接探针仍验证生产缺陷。

从仓库根目录运行，各组使用全新目录：

```bash
D=$(mktemp -d)
cmake -G Ninja -S volumn-cloud-renderer -B "$D/release" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake -G Ninja -S volumn-cloud-renderer -B "$D/clang" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++
cmake -G Ninja -S volumn-cloud-renderer -B "$D/san" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=g++ \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie" -DCMAKE_EXE_LINKER_FLAGS=-no-pie
for name in release clang san; do
  cmake --build "$D/$name" --parallel 3
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir "$D/$name" -j3 -V --no-tests=error
done
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir "$D/san" -R '^m2_image$' --output-on-failure --no-tests=error
"$D/release/volumn-cloud-renderer" 64 10 8 1 --sampler stratified > "$D/stratified.ppm" 2> "$D/stratified.log"
```

### 实测结果、限制与待验收事项

- 改动前 GCC Release M1 为 8/8。改动后 GCC 11.4 Release、Clang 14 Release、GCC Debug ASan/UBSan 各 **12/12**：11 项正向测试、1 项已知链接缺陷复现。两组 Release 执行 96 MiB 限额子用例，Sanitizer 组跳过该子用例。沙箱内 LeakSanitizer 进程检查失败；经授权在沙箱外单独开启泄漏检查，图像资源测试 1/1 通过，未对全套开启泄漏检查。
- M1 与三组 M2 默认 `64 4 8 1` 的 PPM SHA-256 均为 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463`。另以修改前构建的 M1 二进制对比 GCC Release 默认及显式 Legacy，12 组参数输出逐字节一致：`4`、`7 2`、`12 3 1`、`12 4 2 7`、`64 4 8 1`、`19 10 12 123`、`5 1000 5 0`、`32 9 8 7`、`11 8 6 4294967295`、`17 15 9 42`、`23 16 20 2147483648`、`3 25 50 99`。
- `64 10 8 1` 下 Legacy 实取 9、Stratified 实取 10；每种模式 GCC 与 Clang 的 PPM 各自一致。新模式 12² Cornell 逆像素顺序并在路径间额外消耗随机数，逐像素线性均值不变。两模式各 100 万镜头样本，四象限与矩通过 4 倍标准误检查，E[r²] 分别为 0.499941、0.500190。
- 20,000 条固定种子射线中 7,671 条命中，BVH 与列表的命中状态、t、位置、迎射线法线及正反面一致。单叶碰撞测试方向模长 1 和 7，每组 200,000 次；直接与 BVH 逐次结果一致。Legacy seed 42 为 0.631555，新流 seed 42、137 分别为 0.632285、0.632045，均在理论 0.632121 ± 0.00431318 内。
- 临时副本注入单叶双访问、第一象限镜头及重载失败丢弃旧图，单叶统计、几何、采样和资源四项测试均拒绝错误。未更改原三册、CUDA 或云数据。
- **待复核**：请独立检查 Legacy 兼容范围（Linux/glibc 2.35、默认无景深 Cornell）、新模式随机流与非平方格权重、几何边界和资源生命周期。未验证其他 libc、共面等距命中的统一优先级、默认大图、多线程或完整体积输运。生产 sphere_pdf 无参构造仍缺定义；本次未开展 M3/M4，不以统计探针通过代替介质正确性验收。

## 2026-12-25 · M2 后续整理：按模块归档源码

- **目标与范围**：以已独立验收的 M2 提交 `9c1dde3` 为整理前基线，只迁移 [volumn-cloud-renderer/](../volumn-cloud-renderer/) 的 34 个生产源码和头文件；更新 [CMakeLists.txt](../volumn-cloud-renderer/CMakeLists.txt)、源码及[测试](../volumn-cloud-renderer/tests/)的 include 路径。构建目标、命令行和渲染算法不变，未开始 M3。
- **目录索引**：[app](../volumn-cloud-renderer/app/) 为 CLI，[camera](../volumn-cloud-renderer/camera/) 为相机与样本，[core](../volumn-cloud-renderer/core/) 为基础类型和静态定义，[geometry](../volumn-cloud-renderer/geometry/) 为求交与 BVH，[scene](../volumn-cloud-renderer/scene/) 为场景数据和工厂，[render](../volumn-cloud-renderer/render/) 为渲染循环、配置与 Film，[integrators](../volumn-cloud-renderer/integrators/) 为积分器，[sampling](../volumn-cloud-renderer/sampling/) 为随机流、方向采样与 PDF，[shading](../volumn-cloud-renderer/shading/) 为材质与纹理，[media](../volumn-cloud-renderer/media/) 为介质，[io](../volumn-cloud-renderer/io/) 为图像读取与 stb 实现。项目头文件统一从渲染器根目录以 `模块/文件名` 引用。
- **验证命令**：整理前后均使用全新临时构建目录。对 `CXX=g++` 和 `CXX=clang++` 分别执行 `B=$(mktemp -d)`、`cmake -G Ninja -S volumn-cloud-renderer -B "$B" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="$CXX"`、`cmake --build "$B" --parallel 3`、`ctest --test-dir "$B" -j3 --output-on-failure --no-tests=error`。用 `cmp` 对比整理前 GCC 与整理后两组输出，另用 `g++ -std=c++11 -Ivolumn-cloud-renderer -Isrc/external -fsyntax-only -x c++ -` 逐个检查模块头文件。
- **结果**：整理前 GCC、整理后 GCC 11.4 和 Clang 14 各 12/12（11 项正常测试、1 项已知介质链接缺陷复现）；7 张渲染图及 1 份测试纹理逐字节一致。28 个模块头文件独立编译通过。按路径映射替换旧 include 后，所有生产源码和测试与整理前逐字节一致。
- **范围限制**：仅做目录迁移回归，未重跑 Sanitizer 或默认大图。M2 已知限制未变；目录划分与引用路径待复核。

## 2026-12-26 · M2 文档同步

- 以[独立验收记录](progress.md#m2-独立验收)为准，M2 实施条目中的“待验收”是当时状态。实现与验收记录 `9c1dde3`、模块整理 `d3b95b7` 均已推送至 `origin/volumn-cloud-rendering`。
- 同步 [progress.md](progress.md) 和 [math-conventions.md](math-conventions.md) 中的模块路径与行号，修正 [architecture-review.md](architecture-review.md) 的运行脚本链接及本文的历史仓库链接。仅检查文档引用和 Git 状态，未改源码、未重跑渲染测试。M3 尚未实施。

## 2026-12-26 · M3：表面 BSDF、光源与显式 NEE

**实现完成并通过本地验证，待 Architect Agent 独立验收。** 基线 `volumn-cloud-rendering@d3b95b7`，按[架构评审 M3 条目](architecture-review.md#8-开发里程碑与验收)及项目负责人要求实现并实际出图。保留之前的文档同步改动；本次未提交、未推送。

### 实现与范围

以下代码路径相对 [volumn-cloud-renderer/](../volumn-cloud-renderer/)。

- [shading/bsdf.h](../volumn-cloud-renderer/shading/bsdf.h)、[shading/bsdf.cpp](../volumn-cloud-renderer/shading/bsdf.cpp)、`shading/material.h`：按交点返回值类型 BSDF。世界空间单位方向 wo、wi 均从交点向外，法线迎向 wo。eval 返回 f，不含余弦；pdf 为立体角密度。连续样本权重已含 f·cos/pdf，Lambertian 余弦采样后为反照率。理想镜面和光滑玻璃的分支质量与连续密度分开；玻璃用精确非偏振 Fresnel，折射的 radiance 权重含 (ηᵢ/ηₜ)²，全反射只反射。非零 fuzz 仅支持 Legacy。参照 [PBRT-v4 Dielectric BSDF](https://www.pbr-book.org/4ed/Reflection_Models/Dielectric_BSDF)。
- [lights/light.h](../volumn-cloud-renderer/lights/light.h)、[lights/light.cpp](../volumn-cloud-renderer/lights/light.cpp)、`geometry/{hittable,quad,sphere}.h`、[scene/scene.cpp](../volumn-cloud-renderer/scene/scene.cpp)、`scene/scene.h`：场景注册单面 Quad 与 Distant；Cornell 面灯由世界、Legacy 方向提议和新灯共享同一 Quad。交点借用实际几何标识，不按材质或位置猜灯。均匀选灯后，面灯的条件密度为距离平方 / (面积 × 灯端余弦)，方向光输入为指向光源的方向与方向冲激积分强度，条件质量为 1。均匀天空仅在逃逸时求值，不参与 NEE。阴影射线沿几何法线偏移，保留快门时间，有限灯排除目标端点；真空下可见性乘透射率为 0 或 1。参照 [PBRT-v4 Light Interface](https://www.pbr-book.org/4ed/Light_Sources/Light_Interface)。
- [integrators/integrator.h](../volumn-cloud-renderer/integrators/integrator.h)、`integrators/legacy_surface_integrator.h`、[integrators/surface_path_integrator.cpp](../volumn-cloud-renderer/integrators/surface_path_integrator.cpp)、`integrators/surface_path_integrator.h`、`render/render.{h,cpp}`、[app/main.cpp](../volumn-cloud-renderer/app/main.cpp)：默认仍为 Cornell + Legacy；采样器和积分器分别选择。新积分器对连续表面估计 β·f·Li·cos·V/(选灯 PMF × 条件密度或质量)，另用 BSDF 样本权重更新 β。仅当上一非 Delta 顶点已做 NEE 且紧接着命中覆盖范围内的面灯时跳过其发光，相机直见、Delta 后命中及未注册发光体保留。深度含端点：1 只见自发光或天空，2 允许一次散射后到达光源。参照 [PBRT-v4 路径积分](https://www.pbr-book.org/4ed/Light_Transport_I_Surface_Reflection/A_Better_Path_Tracer)，不照搬 MIS。
- [CMakeLists.txt](../volumn-cloud-renderer/CMakeLists.txt)、[tests/](../volumn-cloud-renderer/tests/)：新增 `m3_bsdf.cpp`、`m3_light.cpp`、`m3_visibility.cpp`、`m3_integrator.cpp`、`check_nee_cli.cmake`；调整 `check_invalid_args.cmake`、`m2_sampling.cpp` 与 `odr_headers.h`。新增 sun 测试场景自动选用 NEE，显式请求 sun + Legacy 会被拒绝，以免无声漏算方向光。

### 构建、测试与出图复现

从仓库根目录运行；以下 PPM 是实际输出，交付 PNG 由临时 libpng 工具无损转存并逐通道回读比对，不引入渲染器依赖，未降噪或调整曝光。

```bash
D=$(mktemp -d)
cmake -G Ninja -S volumn-cloud-renderer -B "$D/gcc" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake -G Ninja -S volumn-cloud-renderer -B "$D/clang" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++
cmake -G Ninja -S volumn-cloud-renderer -B "$D/san" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=g++ \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie" -DCMAKE_EXE_LINKER_FLAGS=-no-pie
for name in gcc clang san; do
  cmake --build "$D/$name" --parallel 3
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir "$D/$name" -j3 -V --no-tests=error
done
R="$D/gcc/volumn-cloud-renderer"
"$R" 320 128 10 49 --integrator legacy --sampler stratified > "$D/cornell-legacy.ppm" 2> "$D/cornell-legacy.log"
"$R" 320 128 10 49 --integrator nee --sampler stratified > "$D/cornell-nee.ppm" 2> "$D/cornell-nee.log"
"$R" 320 128 2 49 --integrator nee --sampler stratified > "$D/cornell-nee-depth2.ppm" 2> "$D/cornell-nee-depth2.log"
"$R" 720 100 8 49 --scene sun --integrator nee --sampler stratified > "$D/sun-nee.ppm" 2> "$D/sun-nee.log"
```

| 实际渲染图 | 检查重点 |
|---|---|
| [Cornell Legacy](../images/volumn-cloud-renderer/m3/cornell-legacy.png) / [Cornell NEE](../images/volumn-cloud-renderer/m3/cornell-nee.png) | 320²、128 spp、深度 10、seed 49。两图均保留面灯、玻璃球及焦散；玻璃采用不同 Fresnel 模型、样本消耗不同，不能作为只改变 NEE 的等时间性能对照。 |
| [Cornell NEE 深度 2](../images/volumn-cloud-renderer/m3/cornell-nee-depth2.png) | 同配置仅改深度。遮挡区缺少多次反射填充，玻璃没有足够的路径长度穿过两层界面再接收照明。 |
| [方向光与天空](../images/volumn-cloud-renderer/m3/sun-nee.png) | 720×480、100 spp、深度 8、seed 49。方向光形成硬阴影，天空照亮阴影区，镜面球反射地面与环境。 |

### 本地结果与待验收事项

- 改动前 GCC Release 12/12。改动后 GCC 11.4 Release、Clang 14 Release、GCC Debug ASan/UBSan 各 **17/17**，其中 16 项正向、1 项预期生产介质链接失败。Sanitizer 未启用泄漏检测，跳过 96 MiB 限额子用例；Release 均执行。6 个主要接口头独立编译通过。
- 修改前后 Legacy 比较：沿用 M2 的 12 组 CLI × 两种采样模式，默认/显式 Legacy 输出均与 M2 逐字节相同，64² 基线哈希不变。NEE 的两场景 × 两采样器在 48 像素宽、16 spp、深度 8、seed 49 下跨编译器字节一致，改用 seed 47 输出不同。两场景小图的线性 Film 在编码前逐通道检查有限、非负及实际计数。
- [解析对照](../volumn-cloud-renderer/tests/m3_integrator.cpp)：单位反照率漫反射面正对高度 1、边长 2、单位辐亮度的正方形灯。积分为 4 atan(1/√2)/(π√2) ≈ 0.554126。每算法 4 批 × 32,768 个样本，seed 421–424；NEE 均值 0.554783（SE 0.000774608），Legacy 0.554066（SE 0.000984232），均在 4 SE 内。另验证常量天空 ρL、方向光平面、双灯选灯概率、有限灯前后遮挡、运动遮挡、镜面与玻璃见灯及未注册发光体。10 万次玻璃法向反射率为 0.04022，期望 0.04。
- 临时副本中分别注入重复计光（均值升至 1.1093）、漏除选灯 PMF、错误抑制镜面见灯，三种均被积分器测试拒绝。
- **待独立复核**：光源测度、Delta 权重、发光去重、阴影端点与深度语义。当前仅真空、静态显式 Quad 灯、方向光与常量天空；玻璃阻断直线阴影连接，折射通过路径延续处理。尚未覆盖任意变换灯、退化/极端尺度、共面等距冲突或默认大图。保留硬深度截断，焦散仍有方差；未实现 M4 介质、M8 多策略 MIS 或开展性能结论性实验。

## 2026-12-26 · M3.1：远距离球面自相交修复

**状态：已在生产源码落实，通过本地验证，待 Architect Agent 独立复验。** 基线是 `d3b95b7` 上尚未提交的 M3 工作区，不是单独的 M2 提交。依据[首轮 P1 和补充验收](progress.md#m3-首轮验收)处理；未提交、未推送。

### 根因和实现

- 修复前先保存完整 M3 源码临时副本，GCC Release 17/17 通过，但最小反例方向光、漫反射天空和镜面天空均为 0。远距离求根后，沿射线重建的点可能落入球内，幅度超过原有的浮点偏移。此前的平面解析测试不能检出这个错误。
- [求交模式](../volumn-cloud-renderer/geometry/hittable.h#L16)默认 Raw，保留原来的 t、命中点和法线；[新积分器](../volumn-cloud-renderer/integrators/surface_path_integrator.cpp#L35)明确请求 RefineSurface。[球面校正](../volumn-cloud-renderer/geometry/sphere.h#L49)在物体空间用快门时间 τ 的球心 c(τ)，由 q=o+td 计算 n=(q−c)/‖q−c‖，再取 p=c+rn。仅校正表面交互，不用 p 反推 t，不改变最近交点排序。校正模式忽略零半径球，对无法归一化的退化径向量报告错误。参照 [PBRT-v4 §6.2 Spheres：Refine sphere intersection point](https://www.pbr-book.org/4ed/Shapes/Spheres)。
- `geometry/hittable_list.h`、`geometry/bvh.h` 与 `geometry/hittable.h` 的平移和旋转包装器传递查询模式；旋转后重新单位化校正法线。没有在 hit_record 中增加第二套缓存。发光、光源采样、阴影起点、BSDF 和续射线使用同一命中记录。未改变 offsetOrigin、tMin 或剔除起始物体。仅判断遮挡的查询仍用 Raw。旧派生类需适配第四个虚函数参数，`geometry/quad.h`、`media/constant_medium.h`、`tests/m2_geometry.cpp` 仅同步接口，未改变平面判据和介质算法。
- [CMakeLists.txt](../volumn-cloud-renderer/CMakeLists.txt) 注册 [m3_sphere_spawn.cpp](../volumn-cloud-renderer/tests/m3_sphere_spawn.cpp)：最小反例、距离扫描、玻璃远侧、时变实例、非单位方向、非单位半径、两支与单叶 BVH、复用命中记录及近距离遮挡。

### 构建与复验

从仓库根目录在新的临时目录中运行：

```bash
D=$(mktemp -d)
cmake -G Ninja -S volumn-cloud-renderer -B "$D/gcc" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake -G Ninja -S volumn-cloud-renderer -B "$D/clang" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++
cmake -G Ninja -S volumn-cloud-renderer -B "$D/san" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=g++ \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie" -DCMAKE_EXE_LINKER_FLAGS=-no-pie
for name in gcc clang san; do
  cmake --build "$D/$name" --parallel 3
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir "$D/$name" -j3 -V --no-tests=error
done
```

- 修复前用相同的场景扫描代码链接临时副本，确认最小反例和以下各项错误数；修复后 GCC 11.4 Release、Clang 14 Release、GCC Debug ASan/UBSan 均 **18/18**，含 1 项已知生产介质链接缺陷复现。未开启泄漏检测，仅 Sanitizer 跳过 96 MiB 地址空间子用例。
- 最小反例恢复为方向光 √0.99、两种天空场景 1（RGB 误差范数小于 1e−11）。每组 10,000 条射线，方向光 D=10/20/50 错误数从 0/1,539/3,443 降至 0/0/0；D=50 漫反射天空、镜面天空、IOR=1 玻璃、旋转平移运动玻璃分别从 3,440、3,440、5,156、4,671 降至 0。两种玻璃深度 2 都未提前逃逸，深度 3 都能看到天空。δ=1e−4、1e−7、1e−10 时无遮挡均为 1，加遮挡均为 0。
- 16 组 CLI × 两种采样器，默认与显式 Legacy 在 GCC、Clang 下均与修复前 GCC 输出逐字节一致；Cornell 基线 SHA-256 仍为 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463`。NEE 两场景 × 两采样器的 `54 17 10 895` 重复运行与跨编译器输出一致。
- [修复前](../images/volumn-cloud-renderer/m3.1/sphere-before.png) 与 [修复后](../images/volumn-cloud-renderer/m3.1/sphere-refined.png)：临时 C++ 驱动调用对应版本的新积分器，320²、深度 2、每像素一条中心射线，观察点 (0,0,−50)，投影平面 z=0、宽高 2.2，白色单位球、黑背景、−Z 方向光强度 π。对单位方向 d 令 b²=2500(dₓ²+dᵧ²)，球内投影像素的解析值为 b²/50+d_z√(1−b²)。66,452 个球面像素中，线性红通道绝对误差不小于 1e−10 的个数由 22,864 降至 0，修复后最大误差约 2.26e−11。按项目显示编码写出并无损转存 PNG，未覆盖 M3 的四张历史图。
- **待复验与限制**：请独立复核校正模式的传播、法线及远侧交点。此修复不提供任意尺度下的严格求根误差界，未处理首轮列出的 Quad 绝对阈值问题，也未进入 M4、M8。

## 2027-01-02 · M4.1：介质模型与解析透射率

**状态：实现完成并通过本地验证，等待 Architect Agent 独立验收。** 基线为 `volumn-cloud-rendering@82967ea`。依据工作区已确认的 [D06–D13](decisions.md#m4-设计决策)、[数学契约](math-conventions.md#m4-均匀介质契约)和[第 9.3 节 M4.1](architecture-review.md#m41-介质模型与解析透射率)。保留接手时四份设计文档的未提交改动，未提交、未推送。

### 目标、文件与实现

- [media/medium.h](../volumn-cloud-renderer/media/medium.h)、[media/medium.cpp](../volumn-cloud-renderer/media/medium.cpp)：新增不依赖几何求交、场景、积分器或 Sampler 的均匀非发光介质。构造时校验有限非负标量消光和有限 RGB 单次散射反照率；`propertiesAt` 按值返回常量属性。每通道散射、吸收系数为 $\sigma_t\alpha_c$、$\sigma_t(1-\alpha_c)$，单位为世界长度的倒数，真空不做除法。
- `MediumSegment(ray, interval(t0,t1))` 按原始射线参数构造。入口为 $r(t_0)$，用方向模长把参数差转成世界距离，保留快门时间。方向模长用扩展精度 hypot 计算，避免直接平方或先取 double 倒数导致溢出。对段内有限世界距离 $s$，`at(s)` 返回世界点，`parameterAt(s)` 返回 $t_0+s/\|d\|$。拒绝无效方向、区间、非有限起点和时间；允许正无穷终点。有限段长超出 double 上限时报告溢出，不当成无界段。
- `estimateTr` 只返回解析值 $e^{-\sigma_tD}$，不含几何遮挡、散射权重或 PDF。先判真空或零长度，再判正消光无界段，避免 $0\times\infty$。本阶段限定均匀段，无步进离散误差或 Monte Carlo 方差；浮点舍入及极厚段下溢仍存在。理论对照：[PBRT-v4 §11.2 Transmittance](https://www.pbr-book.org/4ed/Volume_Scattering/Transmittance)。
- [sampling/pdf.h](../volumn-cloud-renderer/sampling/pdf.h)：无状态的 `sphere_pdf` 在类内提供默认构造定义。[medium_statistics.cpp](../volumn-cloud-renderer/tests/medium_statistics.cpp) 移除测试桩，不改统计判据。[CMakeLists.txt](../volumn-cloud-renderer/CMakeLists.txt) 将原 `expected_fail_medium_link.cpp` 改为默认构建的[正向链接与运行测试](../volumn-cloud-renderer/tests/medium_link.cpp)，撤下预期失败脚本和标签（历史脚本见 `82967ea:volumn-cloud-renderer/tests/check_medium_link_expected_failure.cmake`）。用 seed 1、光学厚度 64 触发旧介质命中并实际调用材质 Scatter、生成方向、检查单位长度和球面 PDF。此项只验证旧链路，不是新介质的采样实现。
- [odr_headers.h](../volumn-cloud-renderer/tests/odr_headers.h) 将新头纳入双翻译单元测试；新增 [m4_medium.cpp](../volumn-cloud-renderer/tests/m4_medium.cpp) 和 [m4_transmittance.cpp](../volumn-cloud-renderer/tests/m4_transmittance.cpp) 两项正式 CTest。

### 复现命令

仓库根目录，CMake 4.3.2、Ninja 1.10.1。修改前用相同 GCC Release 配置在独立的 baseline 目录构建，18/18（含 1 项预期失败）。修改后分别全新构建：

```bash
D=$(mktemp -d)
cmake -G Ninja -S volumn-cloud-renderer -B "$D/gcc" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake -G Ninja -S volumn-cloud-renderer -B "$D/clang" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++
cmake -G Ninja -S volumn-cloud-renderer -B "$D/san" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=g++ \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie" -DCMAKE_EXE_LINKER_FLAGS=-no-pie
for name in gcc clang san; do
  cmake --build "$D/$name" --parallel 3
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir "$D/$name" -j3 --output-on-failure --no-tests=error
  sha256sum "$D/$name/cornell_64x64_4spp_depth8.ppm"
done
"$D/gcc/m4_medium"
"$D/gcc/m4_transmittance"
```

### 实测结果与待验收项

- GCC 11.4 Release、Clang 14 Release、GCC 11.4 Debug ASan/UBSan 各 **20/20，全为正向测试**。未开启 LeakSanitizer，只有 Sanitizer 组跳过 96 MiB 地址空间受限子用例。新增介质实现及两项 M4 测试用两套编译器 `-std=c++11 -Wall -Wextra -Wconversion -fsyntax-only` 检查无诊断。
- 从 (2,−3,5) 沿 +Z，方向模长 0.125、1、7、11，区间 [1/模长,3/模长]，入口均为 (2,−3,6)，段长均为 2，时间均为 0.375。单位方向、段内点、参数回算、斜射线与模长 1e−200、1e200 的缩放测试通过。零方向、负入口、倒序、非有限参数及 RGB 各通道非法值均按预期被拒绝（合法的正无穷终点除外）。
- 下表为测试实际输出。两套 Release 另将 17 位输出还原为 double，以 Python `Decimal.from_float` 和 60 位精度的 `exp` 对照，前五项最大绝对误差约 1.25e−17，低于 1e−10；表中极厚段的数学值非零，double 下溢为零。

| 消光 | 世界段长 | 解析参考 | 实测 Tr |
|---:|---:|---:|---:|
| 0 | 10 | 1 | 1 |
| 0.5 | 0 | 1 | 1 |
| 0.5 | 2 | $e^{-1}$ | 0.36787944117144233 |
| 1 | 2 | $e^{-2}$ | 0.1353352832366127 |
| 2 | 5 | $e^{-10}$ | 4.5399929762484854e−5 |
| 0.5 | +∞ | 0 | 0 |
| 0 | +∞ | 1 | 1 |
| 1 | 1e−12 | $e^{-10^{-12}}$ | 0.99999999999900002 |
| 2 | 1000 | $e^{-2000}$ | 0 |

- 斜射线分段相乘与整段之差为 0；长度乘 k、消光除以 k（1e−12、0.25、7、1e12）均符合容差。重复查询、改变反照率与全局 rand 序列哨兵（seed 137）通过。无新介质随机样本。旧单叶统计仍为每组 200,000 次，模长 1、7 下直接与 BVH 逐事件一致，Legacy seed 42 为 0.631555，Stratified seed 42、137 分别为 0.632285、0.632045。
- 三套 Legacy Cornell `64 4 8 1`（16,384 个主样本）均与修改前 GCC 输出逐字节一致，SHA-256 为 `5ab883ea9d81a6107c624947f7ad2f5d3e5572752600784f200821cb42481463`。两套 Release 的 NEE Cornell / Sun × 两采样器 `54 17 10 895`（Legacy 实取 16、Stratified 实取 17 spp）与修改前 GCC 分别一致。M3.1 三组各 10,000 条方向光扫描错误数均为 0，玻璃远侧、运动实例及近距离遮挡回归通过。
- 临时副本故障注入：恢复仅声明的构造函数，正向链接测试与单叶统计均编译成功、链接因目标符号缺失而失败。误用参数差作为段长、遗漏真空特判、光学厚度翻倍、额外调用全局 rand，分别被新测试拒绝。
- **范围与待验收**：请独立复核距离换算、系数与解析 Tr 的极限、异常输入和无桩链接。未改旧介质求交结构、三册、CUDA、M3 几何、Scene、积分器或 CLI；不涉及 M4.2 边界与阴影、自由程、相函数或体积图。未验证其他平台、默认大图或完整体积输运。
