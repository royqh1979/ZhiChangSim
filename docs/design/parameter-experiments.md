# 参数实验、确定性扫描与采样分析设计

状态：执行器第一阶段已实现，UI 尚未开始。执行器的分阶段类型、校验、矩阵、Run 编排、摘要和 Controller 集成见 [参数实验执行器设计](parameter-experiment-executor.md)。UI 实施仍以执行器验收通过为前提。

## 1. 目标与模式

为普通标量 Literal 提供可复现的参数实验。全部实验共享不可变 SimulationPlan 和当前模型设置，不修改源 Document、Literal 公式或 Simulation range，不污染普通 named-run 历史。

首版分为两组协议：

1. **确定性参数扫描**
   - **Independent**：每次只改变一个参数，其余参数保持请求基准值。
   - **Cartesian**：全部选中参数的值做笛卡尔积。
   - 取值来自 Range 序列或自定义列表，不使用随机数。
2. **采样分析**
   - **Monte Carlo**：按参数分布独立生成 N 个随机样本。
   - **Latin Hypercube**：每个参数在 N 个等概率区间各取一个样本，再独立排列组合。
   - 两者共享样本数、设计种子、分布定义和统计结果。LHS 是分层 Monte Carlo；固定设计种子后可复现，但不因此成为确定性扫描。

两组共享参数定义、实验矩阵执行器、Plan、Worker、取消和不可变结果，但不混用取值规则。Monte Carlo/LHS 只在实验矩阵生成阶段不同。

## 2. 参数与取值

- 参数仅限 `Document::isScalarLiteralVariable()` 接受的普通标量 Literal，不包括 Stock、Flow、Data、数组或特殊设置。
- 公开请求和结果使用 nameKey；源画布/表格的 EntityId 只在源 Document 内用于查找元素，不进入 Plan/Run 接口。
- 未参与本次实验的 Literal 保持当前值。基准 Run 使用全部当前值。
- 确定性扫描的每个参数可使用以下来源：
  - **Range**：读取 Simulation range 的 minimum/maximum/step 的副本。
  - **自定义列表**：按用户输入顺序保存有限 double 列表；重复值仅保留首次出现，避免重复 Run。
- 采样分析使用独立的参数分布定义。首版 Monte Carlo 和 LHS 均只支持有限 minimum/maximum 上的连续均匀分布；后续其它分布必须共享同一采样协议，不在 UI 另写抽样算法。
- Range 要求 `minimum <= maximum`、step>0 且全部有限。`minimum==maximum` 时只有一个值。
- Range 序列从 minimum 开始，以 step 递增；最后一个区间不足 step 时仍恰好包含 maximum，不越过端点，也不因浮点舍入重复 maximum。该端点规则需在评审中确认后再实现。
- 自定义列表保持输入顺序。Cartesian 使用稳定行序：首参数最慢、末参数最快，不使用哈希遍历顺序。
- 首版采样不使用 step 或自定义列表，不做参数相关性或离散经验分布。`minimum==maximum` 只会产生重复值，应在参数选择时给出明确警告。

## 3. 实验矩阵与 Run 数

每次批次先执行一次基准 Run，再执行矩阵中的每个 Case。确定性扫描中的重复参数值只生成一次；采样矩阵的每一行都是独立样本，即使数值恰好相同也不删除。目标数量不改变 Run 数。

设第 i 个参数有 `n_i` 个取值：

```text
Independent：1 + sum(n_i)
Cartesian：  1 + product(n_i)
Monte Carlo：1 + N
LHS：       1 + N
```

Cartesian 的乘积在运行前使用可检查溢出和可接受实验规模的显式校验计算，不允许超大分配、整数回绕或界面失去取消入口。首版不设置超出当前需求的极限性能门槛。

每个 Case 保存“nameKey→实际输入值”、不可变 Run、状态和诊断。Run 元数据继续保存全部 Scalar Literal 的当次值，历史结果不随后续编辑改变。

## 4. 采样协议与两个种子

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
- **设计种子**只生成 Monte Carlo 样本或 LHS 样本及排列。
- **Run 批次种子**驱动模型内随机函数，基准和全部 Case 共用，隔离参数变化的影响。
- 两个种子分别保存到结果。未显式固定时可以从时钟生成，但必须保存实际值；重新使用保存的种子可复现同一批次。
- 无随机函数的模型不需要对同一参数组合重复采样。Monte Carlo/LHS 的 N 是实验矩阵行数，不是对同一组合的重复次数。

## 5. Core 与异步边界

建议使用以下值语义模型，具体命名在评审后实现：

```text
ParameterDefinition
├─ nameKey / displayName
├─ Range 或自定义值来源
└─ 生成的实际值序列

ExperimentSpec
├─ Independent / Cartesian / MonteCarlo / LatinHypercube
├─ parameters / target nameKeys
├─ sampleCount（Monte Carlo 和 LHS）
└─ 可选设计种子

ExperimentCase
├─ 实际参数值
├─ shared_ptr<const SimulationRun>
└─ status / issues

ExperimentResult
├─ status / issues
├─ baseline Run
├─ cases
└─ 实际设计种子与 Run 批次种子
```

- Core 先完整校验参数和矩阵规模，再生成矩阵，最后执行 Run；不读取或修改 UI/Document。
- SimulationController 复用 Plan 缓存、QThread、原子取消和 generation。运行中禁止普通 Run、Sensitive2All 和新实验并发。
- 实验 Case 不进入 namedRuns，不自动弹出普通结果 Dock。结果对象发布后不可变，Document 销毁不影响已保存结果。
- 取消不是成功；首版不发布看似完整的部分矩阵。reset/关闭沿用现有 Worker 停止协议。
- 单个 Case 的失败必须保留实际参数和诊断；是否隔离失败并继续其它 Case 在评审中确定，不能静默跳过或把失败当零值。

## 6. 界面草案

- 新增独立 Parameter experiments 入口，不复用 Sensitivity2All 图标。
- 参数页列出全部可扫描 Literal，支持勾选、Range/自定义列表来源和实际序列预览。至少一个参数和一个有效取值才能运行。
- 目标选择复用 Sensitive2All 的源选择规则：标量 Stock/Variable/Flow 可用，Data、Lookup、数组、Comment/Cloud/Connector 不进入列表。
- 模式选择 Independent/Cartesian/Monte Carlo/Latin Hypercube；切换模式保留各参数已输入内容，但不把自定义列表隐式转换为采样分布。
- Monte Carlo/LHS 显示 N、分布和设计种子设置；Range/List 选项只显示当前模式支持的输入。采样分析仍使用同一摘要表和 Case 曲线，不另建一套结果窗口。
- 结果上半部分为摘要表，每行一个 Case，每列显示实际参数值；目标下拉框切换当前目标。首版摘要建议包含 Final value、Average value、Minimum、Maximum 和相对基准差值，具体指标集合在评审中确定。
- 选择 Case 后，下方使用现有时间序列图和表格查看完整 Run；切换 Case/目标/摘要列不重跑。
- 摘要是只读结果，不直接修改 Literal；需要应用某组参数时另设明确命令，不能在查看时写 Document。
- 首版实验配置不写入 QDS/MDL；Simulation range 仍随模型保存。报告和实验配置持久化可作为后续独立阶段。

## 7. 非目标

首版不做参数优化、目标寻优、约束求解、Sobol 指数、参数相关性、联合概率分布、自动并发 Runner 或实验文件格式。也不把 Sensitive2All 的固定 ±10% 协议改写成参数实验的一种隐式特例。

## 8. 验证与 profile

- Range：正负值、零、单点、整除/非整除端点、浮点舍入、非法 Range 和溢出。
- 自定义列表：输入顺序、重复去重、空值、NA/Inf 拒绝。
- Independent/Cartesian：精确矩阵、稳定顺序、基准值、Run 数和目标增加不增加 Run 数。
- Monte Carlo：固定种子黄金矩阵、均匀分布边界、样本行独立性、N=1 和种子复现。
- LHS：固定种子黄金矩阵、每参数每区间恰好一次、排列独立性、N=1、空范围和种子复现。
- 两个种子互不串用；含随机函数时所有 Case 共用 Run 批次种子，Document 不被修改。
- 覆盖缺失参数、非 Literal、无目标、Run 失败、取消、reset、重复启动及不同销毁顺序。
- 真实窗口覆盖参数编辑、模式切换、Run 完成、摘要与 Case 曲线联动，切换不重跑。
- profile 分开记录矩阵生成、基准/Case Run、摘要计算耗时，以及 Run 数、Case 数、样本数和 checksum；profile 一律前台运行 Release，再执行 Release 后 Debug 全量回归。
