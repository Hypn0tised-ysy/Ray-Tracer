# DeepSeek 实现进度记录

本文件记录 DeepSeek 在新分支上的实际实施过程与验证证据。总体路线图与历史评审仍以 [progress.md](progress.md) 和 [architecture-review.md](architecture-review.md) 为准。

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
   - [expected_fail_medium_statistics.cpp](../volumn-cloud-renderer/tests/expected_fail_medium_statistics.cpp) 单独测量直接介质与单叶 BVH 的碰撞率。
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

## 下一步

M0 复验修正已完成，等待确认后再进入 M1（拆分 Film、Scene、Integrator、Camera 与渲染循环）。
