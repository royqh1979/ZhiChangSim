# 参数扫描、分布计算与优化设计

状态：参数扫描执行器已实现（Independent/Cartesian；Core 执行器同时支持 MC/LHS 矩阵与执行），扫描 UI 设计见 [参数扫描 UI 设计](parameter-experiment-ui.md)，待评审。Monte Carlo 数值独立分布、表格型分布的 InlineTable/ModelLookup 来源及 Lookup Fixed/Weighted Choices 分类参数已实施，见 [Monte Carlo 分布计算设计](monte-carlo-analysis.md)；优化功能未实现。执行器细节见 [参数实验执行器设计](parameter-experiment-executor.md)。

## 1. 三个功能族的定位

参数相关分析按**结果的消费方式**分为三个独立功能族，不按算法表面相似性合并：

| | 参数扫描 | 分布计算（蒙特卡洛模拟） | 优化（暂不实现） |
| --- | --- | --- | --- |
| 回答的问题 | 模型行为如何随参数变化；给定候选范围内结论/选择是什么 | 输入不确定时，输出有多不确定、各种结果可能性多大 | 整个参数空间中什么取值最好 |
| 输入语义 | 确定的值序列 | 输入分布 | 目标函数与搜索空间 |
| 每一行的含义 | 刻意构造的情景，可逐个解释 | 可交换的随机样本，只有集合有统计含义 | 搜索过程中的试探点 |
| 结果消费 | 逐 Case 摘要与完整轨迹 | 跨样本聚合统计与分布视图 | 最优解与收敛过程 |
| 结论性质 | 确定、可逐 Case 追溯；无概率、不承诺全局最优 | 概率性；单样本不可解释 | 有收敛承诺（在算法假设下） |

三族共享 Core 执行器基础设施（校验、实验矩阵、共享 Plan 的 Run 编排、种子、不可变结果、取消），但结果分析与 UI 各自独立，不共用一个结果视图。

### 1.1 参数扫描（本期实现）

参数扫描的用户价值收敛为三类：

1. **机理理解**：行为随参数变化的方向、量级与非线性；阈值与质变点（在哪两个相邻取值之间行为翻转）；杠杆比较（哪个参数在可信区间内影响更大）。本用途的首要工具是交互式实时模拟（见 [实时仿真设计](live-simulation.md)）：拖动输入变量即时得到曲线反馈，随手探查；参数扫描负责其中的系统化部分——无遗漏走遍区间、定位阈值所在的相邻取值对、批量比较杠杆。两者双向连接：扫描发现的 Case 可送入交互会话继续探查网格点之间的行为，交互中发现的兴趣值可回灌为扫描取值。扫描结果视图必须保留逐 Case 完整轨迹，摘要表发现异常后能打开该 Case 的曲线追查机制。
2. **确定性鲁棒性验证**：结论在可信区间内是否对所有取值成立。回答"是否存在反例"，不回答"概率多大"；网格覆盖给出网格分辨率内的有界保证，不是分布。
3. **情景比较与有界优选**：在少数刻意构造的候选方案中比较并选择，每个方案的优劣可通过曲线解释。用户自己对方案集合负责。

参数扫描**不是优化**：评估点在开始前全部确定，不根据结果自适应选择下一个点；"最大/最小值"只是网格上的最好者，峰值落在网格点之间即被遗漏。结果视图可以把跨 Case 极值高亮为参考，但 UI 文案不得使用 optimization 等暗示寻优承诺的表述。

Independent 是"一次一因子"（OFAT）扰动，看不到参数交互；Cartesian 才是网格。两者共享确定性、逐 Case 语义，归为一组。

结果展示取舍（已评审）：不以全参数网格和巨大 Run 表为目标。均匀网格只在实时仿真发现兴趣区域后用于一维指标曲线、二维热图/行为分类和边界分析，点击局部 Case 回到 Live；多参数只显示切片，不堆叠全部曲线。拉丁方属于分层 Monte Carlo 分布计算而非网格寻优。[Monte Carlo 分布计算](monte-carlo-analysis.md) 主流程已按整个实验共享 N=10000 个样本行并提供 Run 进度实现，而不是每个参数各采样 N 次；新增表格来源与 Lookup 分类参数沿用同一样本数协议。

### 1.2 分布计算（蒙特卡洛模拟）

在输入变量不确定但假定满足特定分布的前提下，计算目标变量的分布。Monte Carlo 与 Latin Hypercube 同属本组：

- LHS 是分层蒙特卡洛，存在理由是方差缩减——用同样 N 个样本更准确地估计输出分布，不是网格扫描的变体，也不用于寻优。
- 两者共享样本数 N、设计种子、分布定义；每行是可交换样本，不去重、无顺序语义。

不确定性有两个独立来源，分布计算必须分别覆盖：

1. **参数不确定性**：输入参数不准但假定分布 → 采样参数值。LHS 共用 Run 批次种子以隔离模型内噪声；Monte Carlo 使用下述逐 Case 种子。
2. **模型内随机性**：模型含随机函数时，单次 Run 只是一个实现 → 固定或采样参数，默认从系统随机源逐 Case 获取实际种子，显式指定 MC 批次种子时使用独立 MT19937 序列，得到输出的噪声分布。两类来源可出现在同一个 Monte Carlo 批次中；不增加“参数组合 × M 次噪声重复”的二维实验协议。

模型内随机函数是正常建模手段（随机需求、过程噪声等），不是应被分析替代的对象；蒙特卡洛是包裹模型的分析层，两者是建模与分析的关系，不是二选一。

本版详细设计见 [Monte Carlo 分布计算设计](monte-carlo-analysis.md)，包括：

- 输入分布定义：数值参数独立 Fixed 或 Uniform/Normal/Lognormal/Exponential/Gamma/Weibull/Beta/Triangular/Pareto/Bounded power law/Binomial/Negative binomial/Poisson，共享同一采样协议。新增目标包括 Frequency Table/ECDF/Piecewise PDF，三者分别解释表格，并各自选择 InlineTable 或 ModelLookup 来源；Lookup 不是数值分布类型。
- Lookup Model Parameter 的新增目标配置为 Fixed 或 Weighted Choices，使用稳定 choiceKey；每个 Case 先确定分类表，再让普通公式、派生 Data 和数值分布表格引用共享该选择。
- 跨 Case 聚合统计：每个目标的 final/指定时刻值的均值、标准差、分位数；Lookup 分类选择不生成数值均值或分位数。
- 分布视图：直方图、随时间变化的分位数带（不是置信区间）。
- 默认 N=10000；Run 保存完整时间序列的内存占用与 profile 已在现有主流程验收，新表格/分类路径继续复用同一场景审查分配与重复计算。

Core 执行器已实现 MC/LHS 的矩阵生成与 Run 编排（第 4 节协议），数值分布聚合统计与 UI 主流程也已完成；新增表格来源和 Lookup 分类参数应按独立功能门禁实施，不并入扫描结果视图。

### 1.3 优化（暂不实现）

优化是自适应搜索：根据已评估结果决定下一个评估点（梯度法、Nelder-Mead、遗传算法、贝叶斯优化等），需要目标函数定义、可选约束和收敛/提前终止判据。其执行协议是"评估→选点→再评估"的反馈回路，塞不进执行器"矩阵先行、一次算完"的管道；实现时应复用 Plan/Runner，但有自己的迭代控制器。

本期及分布计算阶段均不实现优化。参数扫描结果可以为手工寻优提供参考，但不构成优化功能。

### 1.4 分析深度分层与 Python 互操作

按分析深度划分归属，不在应用内重复造重度统计工具：

- **探索级（应用内）**：实时仿真、参数扫描、基础分布计算视图。价值在建模闭环——改模型、分析、看图、回写参数在同一界面内完成，要求即时反馈和 UI 集成。
- **重度级（Python 生态）**：Sobol 指数、真正的优化算法、贝叶斯校准、出版级图表等。SALib/scipy/Optuna/PyMC 等已成熟，且 LLM 编写 Python 分析脚本的成本很低，应用内重复实现无收益。

互操作的正确投资是**导出与批量接口**，不是嵌入 Python 或用 PySD 替换计算核心：

- Core 是 `.qds` 模型的唯一语义权威；PySD 走 XMILE 且不一定覆盖本项目的扩展语义（DELAY BATCH、SHIFT IF TRUE、宏、NA 规则），用其替代 Core 会造成应用内外结果分裂。
- 保持 XMILE 导出保真；后续可独立立项**命令行批量运行器**（无头运行模型、输出 CSV），天然适配 LLM 驱动工作流，不给应用引入 Python 依赖。
- 与外部工具比对结果时必须对齐积分方法和步长（沿用既有规则）。

## 2. 参数与取值

- 数值扫描参数仅限 `Document::isScalarLiteralVariable()` 接受的普通标量 Literal，不包括 Stock、Flow、Data、数组或特殊设置。Monte Carlo 的 Lookup Model Parameter 是独立分类输入，不套用这条数值 Literal 规则。
- 公开请求和结果使用 nameKey；源画布/表格的 EntityId 只在源 Document 内用于查找元素，不进入 Plan/Run 接口。
- 未参与本次实验的 Literal 保持当前值。基准 Run 使用全部当前值。
- 参数扫描的每个参数可使用以下来源：
  - **Range**：读取 Simulation range 的 minimum/maximum/step 的副本。
  - **自定义列表**：按用户输入顺序保存有限 double 列表；重复值仅保留首次出现，避免重复 Run。
- 分布计算使用独立的参数分布定义：LHS 当前只支持有限 minimum/maximum 上的连续均匀分布；Monte Carlo 已支持多种数值 DistributionSpec。表格型分布与 Lookup 分类参数按新增目标共享同一采样协议，不在 UI 另写抽样算法。
- Range 要求 `minimum <= maximum`、step>0 且全部有限。`minimum==maximum` 时只有一个值。
- Range 序列从 minimum 开始，以 step 递增；最后一个区间不足 step 时仍恰好包含 maximum，不越过端点，也不因浮点舍入重复 maximum。
- 自定义列表保持输入顺序。Cartesian 使用稳定行序：首参数最慢、末参数最快，不使用哈希遍历顺序。
- 采样不使用 step 或自定义列表。当前主流程假定数值参数彼此独立；新增层次化表格选择只表示“先选 Lookup、再按表抽数值”，不自动扩大为通用参数相关矩阵或 Copula。`minimum==maximum` 只会产生重复值，应在参数选择时给出明确警告。

## 3. 实验矩阵与 Run 数

确定性扫描先执行一次基准 Run，再执行矩阵中的每个 Case；重复参数值只生成一次。Monte Carlo/LHS 不执行基准 Run，因为单点对照没有统计意义，模型含随机函数时单次实现也不能作为参考；采样矩阵的每一行都是独立样本，即使数值恰好相同也不删除。目标数量不改变 Run 数。

设第 i 个参数有 `n_i` 个取值：

```text
Independent：1 + sum(n_i)
Cartesian：  1 + product(n_i)
Monte Carlo：N
LHS：       N
```

Cartesian 的乘积在运行前使用可检查溢出和可接受实验规模的显式校验计算，不允许超大分配、整数回绕或界面失去取消入口。首版不设置超出当前需求的极限性能门槛。

每个 Case 保存"nameKey→实际输入值"、不可变 Run、状态和诊断。Run 元数据继续保存全部 Scalar Literal 的当次值，历史结果不随后续编辑改变。

## 4. 采样协议与随机种子

Monte Carlo 对每个参数和 Case 独立生成 `u ∈ [0,1)`，均匀分布下使用：

```text
x_ji = minimum_j + u_ji * (maximum_j - minimum_j)
```

LHS 对第 j 个参数、样本序号 i 使用：

```text
u_ji ∈ [0,1)
x_ji = minimum_j + (i + u_ji) / N * (maximum_j - minimum_j)
```

- LHS 每个参数在每个分层区间恰好采样一次，样本点位于区间内，不只取中点。
- 每个参数使用独立随机排列将 N 个分层值分配到 N 个 Case；不得按排序后的样本直接配对。
- 使用固定 MT19937 协议和明确序列顺序，保证相同输入及种子的实验矩阵逐值一致。
- **设计种子**只生成 Monte Carlo 样本或 LHS 样本及排列；确定性扫描不生成设计种子。
- **Run 批次种子**标识模型随机流批次。Independent/Cartesian/LHS 的全部 Case 共用该种子，隔离参数变化的影响；Monte Carlo 默认从系统随机源逐 Case 获取独立的 **Case Run 种子**，只有显式指定批次种子时才使用独立 MT19937 序列，见 [随机分析输入设计](random-analysis-inputs.md)。
- 设计种子和 Run 批次种子保存到 Result，实际 Case Run 种子保存到 ExperimentCase。默认模式下每个实际值都来自系统随机源并逐个保存；显式复现时相同批次种子和 Case 顺序产生相同 Case 序列。NOISE SEED 不参与 MC。
- Monte Carlo/LHS 的 N 始终是实验矩阵行数，不是每个参数各自的采样次数。Monte Carlo 允许零参数：矩阵仍有 N 行，模型内部随机函数通过逐 Case 种子形成分布；纯确定模型也合法执行并得到同值结果。零参数 LHS 不在本功能范围内。

## 5. Core 与异步边界

```text
ExperimentSpec
├─ Independent / Cartesian（参数扫描）
├─ MonteCarlo / LatinHypercube（分布计算）
├─ parameters / target nameKeys
├─ sampleCount（Monte Carlo 和 LHS）
├─ 可选设计种子
└─ 可选 MC Run 批次种子（独立于 NOISE SEED）

ExperimentCase
├─ 实际参数值
├─ 实际 Case Run 种子
├─ shared_ptr<const SimulationRun>
└─ status / issues

ExperimentResult
├─ status / issues
├─ baseline Run（仅确定性模式；Monte Carlo/LHS 为空）
├─ cases
└─ 实际设计种子与 Run 批次种子
```

- Core 先完整校验参数和矩阵规模，再生成矩阵，最后执行 Run；不读取或修改 UI/Document。
- SimulationController 复用 Plan 缓存、QThread、原子取消和 generation。运行中禁止普通 Run、Sensitive2All 和新实验并发。
- 实验 Case 不进入 RunCatalog 命名 Run，不自动创建普通 Chart 或改变任何 Chart 的 Run 显隐。结果对象发布后不可变，Document 销毁不影响已保存结果。
- 取消不是成功；首版不发布看似完整的部分矩阵。reset/关闭沿用现有 Worker 停止协议。
- 单个 Case 的失败保留实际参数和诊断，继续其它独立 Case；不静默跳过或把失败当零值。
- 逐 Case 摘要（TargetSummary）是参数扫描的只读投影；分布计算的聚合统计是另一类投影，实施时单独定义，不复用"相对基准差值"语义。

## 6. 界面

- 参数扫描 UI：见 [参数扫描 UI 设计](parameter-experiment-ui.md)。设置对话框只产生 Independent/Cartesian 的 ExperimentSpec；结果视图为逐 Case 摘要表加 Case 曲线。
- 分布计算 UI：与扫描分开设计实施，提供分布定义、聚合统计表和分布视图；不复用逐 Case 摘要表作为主要呈现。
- 首版实验配置不写入 QDS/MDL；Simulation range 仍随模型保存。报告和实验配置持久化可作为后续独立阶段。

## 7. 非目标

首版不做参数优化、目标寻优、约束求解、Sobol 指数、参数相关性、联合概率分布、自动并发 Runner 或实验文件格式。也不把 Sensitive2All 的固定 ±10% 协议改写成参数扫描的一种隐式特例。

## 8. 验证与 profile

- Range：正负值、零、单点、整除/非整除端点、浮点舍入、非法 Range 和溢出。
- 自定义列表：输入顺序、重复去重、空值、NA/Inf 拒绝。
- Independent/Cartesian：精确矩阵、稳定顺序、基准值、Run 数和目标增加不增加 Run 数。
- Monte Carlo：固定种子黄金矩阵、均匀分布边界、样本行独立性、N=1 和种子复现。
- LHS：固定种子黄金矩阵、每参数每区间恰好一次、排列独立性、N=1、空范围和种子复现。
- 设计种子与 Run 批次种子互不串用；确定性/LHS 的 Case 共用批次种子，Monte Carlo 默认逐 Case 使用系统随机源，显式复现序列和实际种子保存规则正确，Document 不被修改。
- 覆盖缺失参数、非 Literal、无目标、Run 失败、取消、reset、重复启动及不同销毁顺序。
- 真实窗口覆盖参数编辑、模式切换、Run 完成、摘要与 Case 曲线联动，切换不重跑。
- profile 分开记录矩阵生成、基准/Case Run、摘要计算耗时，以及 Run 数、Case 数、样本数和 checksum；profile 一律前台运行 Release，再执行 Release 后 Debug 全量回归。
