# 数学约定与采样接口

**版本说明**：第 1–5 节记录 `main@79efd8d` 的 [第三册 CPU](../src/restOfYourLife/)；新版差异见 [M2 采样与几何约定](#m2-采样与几何约定)。旧版“限制”是已知偏差或适用前提，并非新渲染器应照搬的规范。第二册仅在明确标注时参与对照。未来接口见末节；完整推导与验证见 [架构评审](architecture-review.md#61-建议固定的数学契约)。

## 1. Ray、距离与时间

[Ray::at](../src/restOfYourLife/ray.h#L16) 使用 $p(t)=o+t d$。`hit_record::factorOfDirection` 是参数 $t$，不是世界距离，也不是快门时间。若 $d\ne0$ 且 $t_1\ge t_0$：

$$
D=(t_1-t_0)\lVert d\rVert,\qquad t_{\rm event}=t_0+s/\lVert d\rVert .
$$

这里 $D$ 为段长，$s$ 为从入口沿光线走过的世界长度。把方向缩成单位向量时，区间端点要同时乘原长度；把方向改成 $k d$（$k>0$）时，同一点的参数要除以 $k$。例如 $d=(0,0,7)$，区间 $[1/7,3/7]$ 的长度为 2 而非 $2/7$。

| 源码位置 | 现状 / 限制 |
|---|---|
| [相机](../src/restOfYourLife/camera.h#L172) | 主射线方向是采样位置减镜头起点，**不保证单位长度**。随机快门时间在 $[0,1)$，递归传播时保留；[运动球心](../src/restOfYourLife/moving_center.h#L21) 按此时间线性插值。 |
| [反射与折射](../src/restOfYourLife/vec3.h#L163)、[玻璃](../src/restOfYourLife/material.h#L103) | 反射保持入射向量长度，玻璃反射分支直接传入原方向；折射计算先归一化。金属和常用方向 PDF 输出单位方向。不能由某个分支推断所有 Ray 都已归一化。 |
| [区间](../src/restOfYourLife/interval.h#L20)、[递归求交](../src/restOfYourLife/camera.h#L125) | `contain` 含端点，`surroud` 不含端点（源码拼写）；Quad 用前者，球用后者。主路径下界 0.001、第二次介质边界求交增量 0.0001 都是参数偏移，不是固定物理长度。 |
| [介质](../src/restOfYourLife/constant_medium.h#L44) | 对边界区间先乘方向长度再抽距离，最后除回。世界单位没有指定为米；若将场景长度放大 $k$ 倍并希望光学厚度不变，消光系数需除以 $k$。 |

## 2. 方向、坐标系与颜色

- **向量语义**：[vec3](../src/restOfYourLife/vec3.h#L12) 使用 double，`point3` 和 `color3` 都是别名。`a*b`（两个向量）是点积；[cwiseProduct](../src/restOfYourLife/vec3.h#L103) 才是 RGB 分量乘。`crossProduct` 使用通常右手叉积。单位化要求向量非零。
- **相机与像素**：[initialize](../src/restOfYourLife/camera.h#L87) 令 $w=\mathrm{normalize}(from-at)$ 指向后方，$u=\mathrm{normalize}(up\times w)$ 向右，$v=\mathrm{normalize}(w\times u)$ 向上，$u\times v=w$。前向是 $-w$。左上为像素 (0,0)，像素中心已偏移半格，列沿 $+u$、行沿 $-v$。垂直 FOV、光圈角和 Y 旋转输入为度，三角函数使用弧度。默认 Cornell 相机看向世界 +Z，此时图像右方是世界 −X，不要把相机轴等同于世界轴。
- **方向采样基**：[onb](../src/restOfYourLife/orthonormalbasis.h#L9) 以所给轴为局部 $w$，取辅助轴 $a$，$v=\mathrm{normalize}(w\times a)$、$u=w\times v$。因此 $u\times v=-w$，与相机基的手性不同。`transform(x,y,z)` 返回 $xu+yv+zw$。对均匀方位角的轴对称分布，镜像不改变方向 PDF，但会改变同一随机样本对应的方向；不宜直接当作右手切线框架。
- **物体变换**：[translate / rotate_y](../src/restOfYourLife/hittable.h#L44) 先把世界射线逆变换到物体空间，保持 $t$ 和时间。平移只改起点，Y 旋转同时旋转起点与方向。交点正变换回世界，旋转法线、不平移法线。现状仅有刚体包装器，未定义通用缩放或体素空间。
- **正反面**：[set_surface_normal](../src/restOfYourLife/hittable.h#L22) 以 $d\cdot n_{\rm out}<0$ 判断 `frontFace`。`normalAgainstRay` 是迎射线的法线，背面为 $-n_{\rm out}$；可按正反面还原外法线。玻璃用 $\eta_i/\eta_t$，前面取 $1/\mathrm{ior}$，背面取 $\mathrm{ior}$。当前 [发光重载](../src/restOfYourLife/material.h#L174) 只在正面贡献。体事件的占位法线没有几何意义。
- **UV**：[球](../src/restOfYourLife/sphere.h#L49) 使用迎射线法线 $n$，$u=(\mathrm{atan2}(-n_z,n_x)+\pi)/(2\pi)$，$v=\arccos(-n_y)/\pi$，所以内外观察会翻转。[Quad](../src/restOfYourLife/quad.h#L103) 的 UV 是两条边方向的局部系数；[图像纹理](../src/restOfYourLife/texture.h#L83) 先夹到 [0,1] 并翻转 V，再按整数像素读取。UV 不等于三维密度坐标。
- **颜色**：线性 RGB 累积、平均后才由 [write_color](../src/restOfYourLife/color.h#L19) 开平方、裁剪并量化。PPM 的 8 bit 值不是线性辐亮度，不能直接用于论文的线性误差指标。当前没有规定物理曝光或完整色彩管理。

## 3. 随机变量与样本数

[CPU 随机源](../src/restOfYourLife/common.h#L17) 是 `std::rand() / (RAND_MAX + 1.0)`，范围 $[0,1)$；`random_double(a,b)` 映射到 $[a,b)$。`random_int(min,max)` 在现用非负索引范围内按闭区间选整数。没有每像素独立流、命令行种子或跨平台序列保证。重排随机调用也可能改变整图。此处不描述 CUDA 的 cuRAND 序列。

[分层采样](../src/restOfYourLife/camera.h#L189) 令 $n=\lfloor\sqrt{N_{\rm requested}}\rfloor$，$i,j=0,\ldots,n-1$。像素中心偏移为 $((i+U_x)/n-1/2,(j+U_y)/n-1/2)$，按实际 $n^2$ 个样本平均。1000 → 961，4 → 4。正整数 spp 是隐含前提。当前 [镜头圆盘拒绝采样](../src/restOfYourLife/vec3.h#L46) 只覆盖第一象限，是缺陷；默认 Cornell 关闭景深，不能据此验证镜头分布。

## 4. PDF 与路径权重

下表中 $\omega$ 是从当前点出发的单位方向。`generate()` 采样，`value(direction)` 求该方向的密度。连续方向 PDF 均相对立体角 $d\omega$，量纲为 $\mathrm{sr}^{-1}$；选对象用离散概率，抽距离用长度密度。三者不能互换。

| 采样方式 | 当前分布与适用条件 |
|---|---|
| [cosine_pdf](../src/restOfYourLife/pdf.h#L31) | $q=\max(0,n\cdot\omega)/\pi$。局部 $z=\sqrt{1-U_2}$，方位角 $2\pi U_1$，再经 onb 变换。 |
| [sphere_pdf](../src/restOfYourLife/pdf.h#L20) | 设计为均匀全球 $q=1/(4\pi)$，不是球灯可见锥。当前构造函数缺定义，启用第三册体散射会链接失败。 |
| [Quad 灯](../src/restOfYourLife/quad.h#L49) | 均匀面积 $q_A=1/A$；命中时 $q_\omega=q_A r^2/\lvert n_L\cdot(-\omega)\rvert$，$r^2=t^2\lVert d\rVert^2$。面积到立体角的 Jacobian 已计入，不能再乘一次。 |
| [球灯](../src/restOfYourLife/sphere.h#L79) | 从球外均匀采可见锥，锥内 $q=1/[2\pi(1-\cos\theta_{\max})]$，$\cos\theta_{\max}=\sqrt{1-R^2/r_c^2}$。$R$ 是半径，$r_c$ 是球心距离。当前固定时间 0，不适用于球内。 |
| [灯列表](../src/restOfYourLife/hittable_list.h#L46) 与 [mixture_pdf](../src/restOfYourLife/pdf.h#L64) | 非空列表等概率选对象，灯方向密度 $q_L=\sum_j q_j/N_L$；再各半选择灯或材质。生成一次，按完整 $q=(q_L+q_M)/2$ 求值。 |

[非镜面递归](../src/restOfYourLife/camera.h#L156) 的等效吞吐量更新为 $\beta'=\beta\odot a\,k/q$。$a$ 是 `attenuation`，$k$ 是 `Scatter_pdf` 的结果。Lambertian 中 $a k=f_s\max(0,n\cdot\omega)$；各向同性介质中 $k=1/(4\pi)$，**没有表面余弦**。`Scatter_pdf` 不是一般 BSDF 的定义，也不等于此处的混合分母。`skip_pdf` 直接乘 attenuation；非零 fuzz 虽走此分支，仍非严格 Delta。

当前只有一条延续射线，命中真实灯才取发光，不另发 NEE 阴影射线。深度在每次递归时减 1，深度耗尽先返回黑色，存在硬截断偏差。不能在未处理重叠贡献的情况下再加显式直连。

## 5. 介质距离与逃逸

[constant_medium::hit](../src/restOfYourLife/constant_medium.h#L24) 的正 `density` 可解释为常量 $\sigma_t$；从有效入口抽 $S=-\ln(U)/\sigma_t$。理论上 $0<U<1$，旧 RNG 可能取零，存在 `log(0)` 风险。给定段长 $D$：

- 段内真实消光的**未条件化**距离密度为 $p_S(s)=\sigma_t e^{-\sigma_t s}$，$0\le s\le D$；积分为 $1-e^{-\sigma_tD}$。换为射线参数密度须乘 $\lVert d\rVert$。
- 逃逸是离散事件，质量 $P(S>D)=T(D)=e^{-\sigma_tD}$，不是在出口处取距离 PDF。按这一分布抽样时，逃逸权重为 1；若碰撞后加权处理吸收，只剩 $\sigma_s/\sigma_t$，不能再乘一次透射率。
- 原接口没有单独的 `sigma_s` 或 `Tr`；将 `isotropic` 颜色解释为反照率是模型解释，不是新 API。第二册和第三册的运行限制见 [介质专项审查](architecture-review.md#4-介质专项审查)。

## M2 采样与几何约定

**2026-12-25 · [新 CPU 渲染器](../volumn-cloud-renderer/) 的实测实现**，不覆盖历史行为。设 $N>0$ 为请求 spp，$R=\lfloor\sqrt N\rfloor$。像素中心为整数坐标，以下抖动在单位正方形上定义，传给相机前减去 $(1/2,1/2)$ 并加上像素坐标。Film 按实际计数求线性均值。

- [Legacy](../volumn-cloud-renderer/sampling/sampler.h#L14) 为默认模式，使用实例私有 glibc `random_r` 顺序流，实际 $R^2$ 个格子。兼容目标是本机 M1 无景深 Cornell；像素遍历次序影响结果，且 seed 0、1 不宜视为不同随机批次。
- [Stratified](../volumn-cloud-renderer/sampling/sampler.h#L27) 使用 SplitMix64，按 seed、像素和样本编号重置，随后顺序取维度。可重放单条路径，不意味着数学独立或路径内部随机调用次序可任意更改。一般变量用 $[0,1)$，对数采样用 $(0,1)$；新模式离散索引用拒绝法消除取模余数偏差。
- [分层位置](../volumn-cloud-renderer/render/render.cpp#L10)：Stratified 精确取 $N$ 次。前 $N\bmod R$ 行各有 $\lfloor N/R\rfloor+1$ 列，其余行各有 $\lfloor N/R\rfloor$ 列。当前行列数为 $C$，先前各行共 $F$ 个格子，列号 $j$ 从 0 起。取 $x=(j+u)/C$、$y=(F+Cv)/N$。每格面积 $(1/C)(C/N)=1/N$，在格内均匀抖动时，等权平均对像素盒式积分无偏。仅 film 位置分层，不代表所有路径维度都分层。
- 两模式的[镜头采样](../volumn-cloud-renderer/sampling/sampling.h#L34)均为完整单位圆盘，$r=\sqrt u$、$\phi=2\pi v$，相对单位圆盘面积的 PDF 为 $1/\pi$。有景深时不复刻旧版四分之一圆盘缺陷。[空灯列表](../volumn-cloud-renderer/integrators/legacy_surface_integrator.cpp#L44)只用材质提议，分母为 $q_M$，不是 $q_M/2$。
- [AABB](../volumn-cloud-renderer/geometry/aabb.h#L52) 在原射线参数域裁剪闭区间，平行轴的正负零均直接判断起点是否在 slab 内。运动球合并两个端点的完整包围盒，适用于快门区间内的线性运动。[单叶 BVH](../volumn-cloud-renderer/geometry/bvh.h#L39)只求交一次；等距材质优先级未统一。

## M3 表面光输运约定

**2026-12-26 · M3.1，真空表面路径。** 默认仍为 Legacy，`--integrator nee` 启用新积分器。采样器与积分器是两个独立选项。以下约定不自动扩展到体积事件。

- [球面校正](../volumn-cloud-renderer/geometry/sphere.h#L49)：Raw 保留 $q=o+td$；RefineSurface 在物体空间按快门时刻 $\tau$ 取 $n=(q-c(\tau))/\|q-c(\tau)\|$，交互点 $p=c(\tau)+rn$ 随实例变换返回世界空间。用原始 $t$ 排序及裁剪，不以校正点反推距离。阴影与延续从校正点向出射侧偏移，不排除同一物体远侧。
- [BSDF](../volumn-cloud-renderer/shading/bsdf.h#L7)：世界空间单位方向均指向交点外，$\omega_o=-\hat d$，法线迎向 $\omega_o$。`eval` 返回 $f$，不含余弦。连续样本 `weight` 已含 $f\cos\theta/q_\omega$；Delta 样本用离散质量，不除以零方向 PDF。玻璃按 Fresnel 质量选支，折射的辐亮度权重含 $(\eta_i/\eta_t)^2$。延续只乘一次 `weight`。
- [光源](../volumn-cloud-renderer/lights/light.h#L11)：`wi` 从接收点指向光源。单面 Quad 正面条件密度 $q_\omega=r^2/(A\cos\theta_L)$，方向光条件质量为 1，强度已对方向冲激积分。一次直连为 $\beta\odot f\odot L_i\,\cos\theta\,V/(P_l q_l)$，其中 $P_l$ 为选灯 PMF，$q_l$ 按光源类型取密度或质量。[真空可见性](../volumn-cloud-renderer/scene/scene.cpp#L53) 为 0 或 1，不是未来介质的完整阴影透射率。
- [计光与深度](../volumn-cloud-renderer/integrators/surface_path_integrator.cpp#L46)：常量天空只在逃逸时计入。仅当上一个连续散射顶点已采用 NEE，才抑制下一跳命中已注册面灯的发光；相机直见、Delta 后命中及未注册发光体保留。深度 1 只见发光或天空，深度 2 允许一次散射后见灯。M4 的纯介质边界不应被当成新的散射顶点。

## M4 均匀介质契约

**2027-01-02 · 已确认的设计约定，非已实现行为。** 仅适用于[新介质路径](architecture-review.md#9-m4-均匀参与介质)，不改变第 5 节旧介质或 M3 真空基线。世界长度暂不指定为米，时间为快门时间，与距离和光学厚度不同。

**M4.1 · 物理量与距离。** 有限标量 $\sigma_t\ge0$，有限 RGB 反照率 $\boldsymbol{\alpha}\in[0,1]^3$，每通道 $\sigma_{s,c}=\sigma_t\alpha_c$、$\sigma_{a,c}=\sigma_t(1-\alpha_c)$，三个系数均为世界长度的倒数。零消光时两者为零，反照率不参与计算，不做 $0/0$。非发光。对 $r(t)=o+td$，$d$ 有限且非零，前向段 $0\le t_0\le t_1$，起点参数有限，终点允许 $+\infty$：

$$
x_0=r(t_0),\quad \hat d=d/\|d\|,\quad D=(t_1-t_0)\|d\|,\quad
x(s)=x_0+s\hat d,\quad t(s)=t_0+s/\|d\|.
$$

不把校正后的表面点反推为几何参数。均匀段 $T(D)=\exp(-\sigma_tD)$；$D=0$ 或 $\sigma_t=0$ 先返回 1，避免 $0\cdot\infty$；正消光无限段返回 0。解析 Tr 不消耗随机数。分段透射率相乘，光学厚度相加；若世界尺寸放大 $k>0$ 倍而保持光学厚度，系数应除以 $k$。

**M4.2 · 介质状态。** 由 [frontFace 与迎射线法线](../volumn-cloud-renderer/geometry/hittable.h#L30)还原外法线 $n_g$。附有内外接口时，出射方向与 $n_g$ 点积为正取外侧、负取内侧；纯切触无穿越，不切换。没有接口则延续当前介质。反射不换侧，透射才换侧。纯边界只推进几何游标，不能扣掉一段固定物理长度、改变快门时间或视为散射。

**M4.3 · 距离与事件测度。** 对 $\sigma_t>0,D>0$，用 [nextOpen1D](../volumn-cloud-renderer/sampling/sampler.h#L45) 产生 $U\in(0,1)$，取 $S=-\log(1-U)/\sigma_t$，数值上用 `-std::log1p(-u)/sigmaT`。$S<D$ 为碰撞，否则逃逸。真空和零长度段直接逃逸。碰撞密度相对世界长度 $ds$，换成 $dt$ 再乘 $\|d\|$；逃逸是离散质量，不是出口距离密度：

$$
q_s(s)=\sigma_t T(s),\quad 0\le s<D,\qquad
P_{\rm esc}=T(D),\qquad \int_0^D q_s(s)\,ds+P_{\rm esc}=1.
$$

$$
W_{\rm collision}=\frac{T(s)\boldsymbol{\sigma}_s}{q_s(s)}=\boldsymbol{\alpha},
\qquad W_{\rm escape}=1.
$$

直接返回化简后的权重，不用数值下溢后的透射率做除法。先用 RGB 分量乘更新一次吞吐量，再估计直连或方向延续。全零权重可终止，不再按反照率抽吸收/散射。不同均匀段在到达界面后可用新随机数重新抽样，这是指数分布的无记忆性；不在同一段重复抽样取最小值。

仅统计碰撞样本时，有限正长度段的 CDF 与均值是条件量，不能用无限指数分布的均值 $1/\sigma_t$ 作参考：

$$
F(s\mid S<D)=\frac{1-e^{-\sigma_t s}}{1-e^{-\sigma_tD}},
\qquad E[S\mid S<D]=\frac{1}{\sigma_t}-\frac{D}{e^{\sigma_tD}-1}.
$$

**相函数。** 世界空间单位方向均向外，$\omega_o=-\hat d$ 指向上一顶点，$\omega_i$ 指向下一点。各向同性 $p=q_\omega=1/(4\pi)$，测度为全球立体角 $d\omega$。方向样本若返回 value 和 pdf，则延续只乘一次 $p/q_\omega=1$，无表面余弦、反照率或额外距离 PDF。真实事件从 $x(S)$ 出发，不使用伪法线偏移。

**M4.4 · 直接光照。** 令 $\beta$ 已含当前距离事件权重，$V$ 为实体可见性，$T_k$ 为阴影段透射率，$P_l$ 为选灯 PMF，$q_l$ 为条件方向密度或 Delta 质量。一次 NEE 贡献为

$$
\Delta L=\frac{\beta\odot F\odot L_i}{P_lq_l}\,V\prod_k T_k,\qquad
F=\begin{cases}
f_s\,|n\cdot\omega_i| & \text{surface},\\
p(\omega_o,\omega_i) & \text{medium}.
\end{cases}
$$

阴影查询已返回 $V\prod_k T_k$ 时只乘一次；不再抽主路径式碰撞。主路径若已抽自由程，不能再乘该段 Tr；若单独计算确定性直达项，则应显式乘 Tr，不能把两种直达估计直接相加。方向光只由 NEE 处理，常量天空由逃逸处理。已覆盖的注册面灯沿用 M3 发光去重，穿过纯界面不重置状态。权重推导只针对所估计的路径项；限制一次体散射或有限深度对完整解仍有截断偏差。

## 待定事项

以下均不是原版已实现的约定。确定后应记录适用版本、公式与测试，不覆盖上述历史行为。

| 待定项 | 候选及检查方法 |
|---|---|
| 介质方向与 HG 符号 | 候选沿用 PBRT 双向外：$\omega_o=-\hat d_{\rm in}$，$\omega_i$ 指向下一点。令 $\mu=\omega_o\cdot\omega_i$，则分母含 $1+g^2+2g\mu$，$E[\mu]=-g$。若以传播方向量角，改用减号，均值为 $g$。正 $g$ 都应偏向沿原传播方向前进。 |
| 物理单位、介质和体素空间 | 待定世界尺度、稠密网格中心/节点、越界背景、缩放与端点策略。候选为世界点 → 逆介质变换 → NanoVDB 自带 world-to-index；不能把边界球变换重复施加到密度。用仿射场、负索引、方向缩放与已知光学厚度验证。 |
| 权重与测度接口 | M4 已选择标量消光、加权吸收与预除距离概率的样本权重，见上节。分通道消光、MIS 接口、RR 与后续多散射深度策略仍待定。Null 不是真实散射。 |
| Sampler 与 Film | M2 两种模式见上。长期默认策略、生产多线程调度、滤波、线性文件格式和色彩标定仍待定。 |
