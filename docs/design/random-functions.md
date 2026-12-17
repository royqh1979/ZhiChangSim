# 随机函数与 Run 随机流设计

## 1. 范围

实现当前函数表已登记的 `RANDOM`、`NORMAL`、`LOGNORMAL`、`POISSON`、`EXPRND`，支持标量/数组、宏、Euler/RK4、固定种子和独立 Stream ID。其它 RANDOM 分布、NOISE RNG、Data、延迟/状态函数和蒙特卡洛实验界面另行实现。

随机函数是建模手段：随机需求、过程噪声等直接进入模型属正常使用。含随机函数模型的输出分布分析经蒙特卡洛重复（固定参数、变化 Run 种子）进行，见 [参数扫描、分布计算与优化设计](parameter-experiments.md) §1.2；交互式模拟用固定会话种子冻结噪声以隔离参数效应，见 [交互式模拟设计](live-simulation.md) §3.3。

参考：[RANDOM Functions](https://www.vensim.com/documentation/fn_random.html)、[NOISE SEED](https://www.vensim.com/documentation/noise_seed.html)、[NOISE RNG](https://www.vensim.com/documentation/noise_rng.html)、[Stream ID](https://www.vensim.com/documentation/stream_id.html)。

## 2. 调用与复现语义

- Vensim 每次实际调用都会取新值。因此初始化、每个时间步、Euler/RK4 各阶段、每次宏调用和每个数组元素都独立取样，不按公式文本缓存结果。
- 求值顺序继续由 Plan 决定。相同 Document、设置、执行顺序和种子必须逐点一致；不同积分方法没有序列一致的承诺。
- 随机状态归 EvaluationContext/Run 所有，不进入 Plan、Document 或历史 Run 的共享状态。新 Run 总是重新初始化随机流。
- 使用 `std::mt19937`。目标是本实现可复现及正确分布，不宣称与 Vensim SIMD MT 的位级序列一致。

## 3. Stream ID 与 NOISE SEED

- Stream ID 0 使用默认流。未设置 NOISE SEED 时，每个 Run 的 EvaluationContext 从当前高精度时钟生成种子，不使用固定默认值；显式设置后每次 Run 才逐点可复现。
- 模型通过 Document 专用配置入口设置可选 NOISE SEED；只接受有限、非负、不超过 2^31-1 的整数数值字面量，在初始化求值前装配。动态公式报告 `invalid-noise-seed`。
- 非零 Stream ID 使用独立流并以该 ID 初始化。相同 ID 的调用共享流，添加其它同 ID 调用会改变后续序列；不同 ID 互不影响。
- ID 必须有限、非负、为整数且不超过 2^31-1。动态 ID 按当前求值值选择流，不为每个公式调用点另建全局状态。
- `NOISE RNG` 当前不支持，出现时报告 `unsupported-noise-rng`，不能静默忽略引擎选择。

## 4. 函数规则

| 函数 | 参数 | 规则 |
| --- | --- | --- |
| RANDOM(min,max[,stream]) | min < max | 在 (min,max) 内均匀取样，排除端点 |
| NORMAL(mean,stddev[,stream]) | stddev >= 0 | 正态分布；stddev=0 返回 mean |
| LOGNORMAL(mean,stddev[,stream]) | mean > 0，stddev >= 0 | 以输出均值/标准差换算对数空间参数；mean=0 且 stddev=0 时返回 0 |
| POISSON(mean[,stream]) | mean >= 0 | Poisson 整数分布；mean=0 返回 0 |
| EXPRND(mean[,stream]) | mean > 0 | 均值为 mean 的指数分布 |

LOGNORMAL 使用输出均值 m 和标准差 s 计算：

```text
sigma² = ln(1 + (s/m)²)
mu = ln(m) - sigma²/2
value = exp(N(mu,sqrt(sigma²)))
```

所有输入必须有限；其它非法参数返回明确求值失败。除 RANDOM 自身区间外，这些签名不涉及 Vensim 的通用拉伸/截断参数。

## 5. 执行结构

- 通用映射求值复用 timeFunction 的连续 slot、固定数值存储和数组广播，参数从左到右各求值一次。
- RandomStreamState 以 `QHash<StreamId,std::mt19937>` 保存当前 Run 的流，首次使用时按默认种子或 Stream ID 创建。
- 标量每次调用取一个样本；数组按输出 flat 顺序逐元素取样；宏展开不发生时，每次实际宏调用独立取样。
- 不支持或非法输入在求值时失败，不伪造 0 或 NaN 继续运行。

## 6. 验证与 profile

- 相同种子逐点一致，不同 NOISE SEED 序列不同，非零 Stream ID 独立，同 ID 共享。
- 数值字面量 NOISE SEED、非法/动态 seed 和 NOISE RNG 诊断。
- 五种函数的边界、非法参数、标量/数组、宏、Euler/RK4、取消和失败前缀。
- 大样本范围、均值和标准差采用固定种子的宽松统计容差，不用单次随机值判断分布。
- SimulationProfile 增加五函数组合负载，记录总耗时、归一化耗时、样本数、checksum 和随机流数量；检查没有全局状态或逐调用流对象分配。
- Release 后 Debug 全量回归及完整 XMILE corpus。

## 7. 完整 RANDOM 公共协议

新增函数使用现有 Run 内 RandomStreamState，不增加跨 Run 状态。公共参数按官方协议在适用时执行 stretch、shift，再在闭区间 [m,x] 内接受结果；RANDOM UNIFORM 仍排除端点。2000 次拒绝后返回 NA，非法参数仍走求值错误。r=0 时结果是常量 h，只有位于区间内才有效。

`mappedFunction` 保留容量 4；扩展 RANDOM 使用编译期容量 7 的同一模板实现，不扩大旧函数的参数数组。新分布的变换/截断由 `RandomFunctions.h` 的普通模板函数提供，算法回调只负责从标准分布生成一个样本。

### 第一组连续分布

- `RANDOM 0 1()` 与 `RANDOM UNIFORM(0,1,0)` 共用当前均匀流。
- `RANDOM EXPONENTIAL(m,x,h,r,s)`：先取均值 1 的指数样本。
- `RANDOM GAMMA(m,x,O,h,r,s)`：取 order=O 的 Gamma 样本；O<1 时按官方说明警告并使用 1。
- `RANDOM WEIBULL(m,x,S,h,r,s)`：形状 S 必须大于 0，标准 Weibull 的 scale 设为 `1/Gamma(1+1/S)`，使拉伸前均值为 1；S=1 与 Exponential 一致。

所有标量/数组参数先按现有 mapped 协议求值；数组按逻辑行主序逐元素取样。变换后的结果再检查 m/x，非法或非有限输入不会进入截断循环。

### 第二组正态与离散分布

- `RANDOM NORMAL(m,x,h,r,s)`：h 为均值、r 为标准差，r=0 返回位于区间内的常量 h。
- `RANDOM BINOMIAL(m,x,P,N,h,r,s)`：P 位于 [0,1]，N 四舍五入为非负整数，使用二项样本后执行 stretch/shift/truncate。
- `RANDOM NEGATIVE BINOMIAL(m,x,P,N,s)`：P 必须大于 0 且不超过 1，N 四舍五入为正整数。标准负二项产生的是失败次数，官方输出需要再加上 N；本组没有 h/r 参数。
- `RANDOM POISSON(m,x,M,h,r,s)`：M 非负，Poisson 整数样本再执行 stretch/shift/truncate。

离散函数的整数性只在 stretch/shift 前承诺，变换后允许非整数。标准库参数先检查并转换，不把负数、非整数 N 或无效概率传给分布对象。

### Beta 与 Triangular

- `RANDOM BETA(m,x,A,B,h,r,s)`：A、B 必须大于 0，分别取两个标准 Gamma 样本并以 `g1/(g1+g2)` 构造 Beta；非有限或零分母样本丢弃并计入截断次数。
- `RANDOM TRIANGULAR(m,x,S,P,T,s)`：要求 S<T 且 P 位于 [S,T]，使用解析逆 CDF；本签名没有 h/r，S/P/T 本身决定位置和形状。

两者继续使用公共变换和最多 2000 次拒绝。Beta 的均值/方差及 Triangular 的分段 CDF 同时使用 C++ 黄金断言和 SciPy 独立校验。

### RANDOM LOOKUP

`RANDOM LOOKUP(look,m,x,h,r,s)` 的首参绑定 LookupLayout 固定下标，并在求值时读取 Request 的 SimulationLookupValues，不作为普通数值参数求值。映射求值跳过首参，其余五个数值参数仍只求值一次。

每个公式求值点先以 Lookup 分段面积生成非负 PDF 的累计分布，零/负面积、负密度和非有限定义明确失败。每个数组元素可复用该次调用的 CDF，不写回 Plan 或定义。抽样对均匀值执行分段反演：密度随 x 线性变化时使用二次面积方程，而不是对 x 做普通线性插值。抽样后再执行 stretch/shift/truncate，2000 次后返回 NA。

### 同名表格抽样函数

状态：已按本节实现，Release、Debug 全量 CTest 均为 60/60。

新增 `RANDOM FREQUENCY`、`RANDOM ECDF` 和 `RANDOM PIECEWISE PDF`，分别对应加权离散分布、经验累计分布和分段线性概率密度。分布类型与表格来源正交，每个函数按参数个数提供两种形式：

```text
RANDOM FREQUENCY(x, weight, m, x, h, r, s)       // 7 参数，直接 X/Y 数组
RANDOM FREQUENCY(lookup, m, x, h, r, s)          // 6 参数，Lookup 引用
RANDOM ECDF(x, cumulative, m, x, h, r, s)
RANDOM ECDF(lookup, m, x, h, r, s)
RANDOM PIECEWISE PDF(x, density, m, x, h, r, s)
RANDOM PIECEWISE PDF(lookup, m, x, h, r, s)
```

- 参数个数唯一选择重载，不按显示名或运行时值猜测。6 参数首参按 LookupCallNode 绑定 LookupLayout；7 参数首两参是普通数组表达式，只求值一次且不进入输出数组的逐元素广播。其余五个公共参数继续逐元素映射。
- 直接表格必须是一维、等长、非空数组；X 有限且严格递增。Frequency 权重非负且总和为正；ECDF 累计概率严格递增、位于 `(0,1]` 且末值为 1；Piecewise PDF 密度非负、总面积为正。直接输入不自动排序、合并重复 X 或插值 ECDF。
- Lookup 形式读取当前 Request 的不可变 LookupValues，只使用 X/Y；LookupKind 仍服务普通查表，不改变新函数的分布解释。既有 `RANDOM LOOKUP` 的名称、签名和 LookupKind 行为完全保留，不改成新函数兼容层。
- Frequency 抽取确切 X 值；ECDF 取首个满足 `U <= F(x)` 的 X；Piecewise PDF 按连续分段线性密度面积反演。三者抽样后执行既有 stretch/shift/truncate 和 2000 次拒绝协议，离散整数性只在变换前成立。
- 每个公式求值点只解析一次表格并构造所需累计数据，同一调用的所有输出数组元素复用；其它 RK 阶段或动态表格变化按新求值点重新计算，不把可变表格缓存进 Plan。抽样算法与 Monte Carlo 共用 Core 内部实现，公式层不得依赖 experiment 模块类型。
- 输出数组形状只由所有者与普通映射参数决定，表格数组的维度不得把调用扩张成额外表格维度。宏、Euler/RK4、随机 Stream ID、错误前缀和取消沿用现有规则。

验证覆盖两种来源的黄金序列、单点 Frequency/ECDF、非法形状/X/权重/累计概率/密度、直接表格不参与输出广播、Lookup 备选表 Request 隔离、宏和数组输出、固定种子及完整 XMILE corpus。Profile 分别记录表格解析/CDF 构造次数、输出元素样本数、分配和完整 Run；不得按元素重复构造 CDF。
