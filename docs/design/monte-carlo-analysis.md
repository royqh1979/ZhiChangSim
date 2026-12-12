# Monte Carlo 分布计算设计

状态：已定稿，实施中。本功能属于 [参数扫描、分布计算与优化设计](parameter-experiments.md) 的分布计算族，复用 [参数实验执行器](parameter-experiment-executor.md)，不复用逐 Case 扫描摘要视图。

## 1. 定位与范围

在用户假定输入参数服从指定分布的前提下，通过 Monte Carlo 样本估计目标变量的输出分布，回答“结果有多不确定、各种结果可能性多大”，不寻找最优参数。

首版包括：每个常量独立的 Fixed 或随机分布、总样本数、自动种子、可取消的同步执行与进度、最终值统计、直方图、标准箱线图，以及随时间变化的均值和分位数带。默认总样本数 **N=50000**，实际 Run 数为 **N**。本版不执行基准 Run：单点对照没有统计意义，模型含随机函数时单次基准实现更不能代表正常状态。确定性参数扫描仍保留其基准语义。

N 是整个实验共享的样本行数，不是每个参数各自的采样次数。每一行同时包含所有选中参数的一次取值，未选中的 Literal 保持当前值。矩阵和 Case 仍由现有 Core 生成，不在 UI 另写抽样算法。

非目标：LHS、参数相关性、联合概率、模型内随机种子重复试验、Sobol 指数、自动优化、网格 UI、实验配置持久化、自动提升为命名 Run、Python 内嵌、出版级统计图。实验 Case 不进入 RunCatalog，不改变 lastRun 或现有 Chart 显隐。

## 2. 配置与执行流程

Simulation → **Monte Carlo...** 打开独立模态对话框；对话框显示期间不能操作其它应用窗口：

- 参数表直接列出全部 Scalar Literal，每行同时显示分布类型和全部字段，不需要先选中变量。默认全部为 Fixed 当前值；每行可独立改为 Uniform、Normal、Lognormal、Exponential、Gamma、Weibull、Beta、Triangular、Pareto、Bounded power law、Binomial、Negative binomial、Poisson 或 Lookup (custom)。参数字段按行内类型变化，不使用含义模糊的 A/B/C 列。
- 可选截断与分布参数合并在同一单元格，只在需要时显示；不预留独立截断列。Normal 等无界分布可设置上下界，Pareto 可设置上限，Fixed/Uniform/Bounded power law 等不需要额外截断的类型不显示冗余字段。
- 抽样复用现有 random_functions 与 std 分布协议，不在 UI 另写算法。Pareto Type I 使用 `Xm / U^(1/alpha)`；有界幂律使用区间逆 CDF，alpha=1 时退化为对数均匀分布。Lookup 使用模型内不可变 LookupDefinition 作为经验分布。
- 目标表列出无维度 Stock/Variable/Flow，可勾选一个或多个目标。默认选择当前 Workbench；没有时选择首个 Stock，否则首个合法变量。
- `Sample count` 默认 50000，必须为正整数。种子由执行器自动生成并仅保留在底层结果/测试中，主界面不显示固定种子入口，也不强调复现。
- Start 前只校验并产生 ExperimentSpec，不触发 Run。参数重复定义、空目标、非法分布参数或样本数给出明确提示，不写 Document、不产生 undo。

执行流程：

```text
ExperimentSpec
  → prepareSimulationPlan（复用现有缓存）
  → N 个 Monte Carlo Case
  → 聚合 DistributionResult
  → 一次性发布不可变结果
```

使用 UI 线程同步循环和现有 Plan/generation/原子取消，不创建 Worker/QThread。每个 Run 后调用一次 `QCoreApplication::processEvents()` 更新标准 QProgressDialog 并处理取消。开始新实验前不得与普通 Run、Sensitivity 或其它实验并发；Live 按既有抢占规则处理。processEvents 中的 reset、重复 Start 和关闭由 generation 与 QPointer 防护，过期结果不发布。取消或 reset 时不发布部分矩阵或部分分布。单个 Case 失败保留诊断并继续其它 Case；聚合只使用 Completed Case，并在界面明确成功/失败数量和总体失败状态，不把失败当零值。

## 3. 参数分布描述与抽样

`DistributionKind` 按上述 UI 类型逐项定义，Fixed 保持当前值或用户编辑值。`ExperimentParameter::source` 在原有 Range/List 之外增加不可变 DistributionSpec；确定性扫描语义不变，采样模式只使用该描述。

- Uniform：min/max；Normal：mean/stddev；Lognormal：输出 mean/stddev；Exponential：stretch/shift；Gamma：order/stretch/shift；Weibull：shape/stretch/shift；Beta：alpha/beta/stretch/shift；Triangular：left/mode/right。
- Pareto：scale(Xm)/shape(alpha)，`Xm>0, alpha>0`；Bounded power law：min/max/alpha，边界为正且 min<max。
- Binomial：probability/trials/stretch/shift；Negative binomial：probability/required successes/stretch；Poisson：mean/stretch/shift；Lookup：不可变 LookupDefinition/stretch/shift。
- 连续分布的标准样本通过现有 random_functions 协议和公共截断模板处理；离散函数只承诺变换前整数性。Pareto 使用 `Xm/U^(1/alpha)`；有界幂律在 alpha≠1 时使用区间幂律逆 CDF，alpha=1 使用 `xmin*(xmax/xmin)^U`。
- 非法参数、非有限样本和达到拒绝次数上限必须产生明确诊断，不得把 NA 当作正常样本参与统计。UI 只负责生成描述，不复制抽样、分布转换或拒绝逻辑。

## 4. 进度与生命周期

进度以 Run 为确定总量：N 个 Case。同步执行循环报告已完成 Run 和总 Run 数；独立模态 QProgressDialog 显示 determinate 进度及 Case 计数。进度对话框只在执行期间显示，取消、完成或失败时自动关闭，不需要额外确认继续。

- 样本阶段每完成一个 Run 增加一次，首个样本完成时为 1/N；聚合期间保持 N/N，发布时完成并关闭进度对话框。
- 每次完成一个 Run 更新一次 QProgressDialog，循环同时检查协作取消；最后完成通知必须发送。
- 进度通知只更新显示，不发布部分结果。Cancel 关闭进度对话框、清空结果区并显示 Cancelled 状态，Completed/Failed 才替换为结果或诊断。
- Document reset、重复 Start、关闭对话框、Controller/Document 不同销毁顺序均沿用 generation；过期进度和结果不得修改新一代会话或已关闭对话框。

## 5. 独立分布投影

新增 Core 分布分析类型，不把 TargetSummary 改造成概率类型：

```text
DistributionStatistics
├─ count
├─ mean
├─ sampleStandardDeviation（N-1；N=1 时为 0）
├─ standardError
├─ minimum / maximum
└─ p05 / p25 / p50 / p75 / p95

DistributionTimePoint
├─ time
├─ count / mean
└─ p05 / p25 / p50 / p75 / p95

TargetDistribution
├─ nameKey / displayName / unit
├─ finalStatistics
└─ timePoints
```

- 只聚合 Completed Case 的标量序列；空集合给出无数据状态，不伪造零均值或零方差。
- 分位数按排序样本线性插值，端点和 N=1 明确定义；样本标准差使用 N-1，N=1 时为 0。
- 最终值取各 Run 的最后一个有效样本。最终值或时间为 NA/非有限时，该目标统计明确失败并给诊断，不静默跳过样本。
- 时间点取所有成功 Run 的时间并集；只有该时刻存在有效值时才计入。每个时间点保存 count，不能把提前终止的 Case 当成持续样本。分位数带只表示样本分位数，不是模型置信区间或预测区间。

## 6. 结果界面

对话框上部为参数/目标/样本配置和 Start/Cancel/进度，下部为结果区：

- 目标切换不改实验、不重新执行。
- **Summary**：当前目标的 count、mean、sample stddev、standard error、min、P05、P25、P50、P75、P95、max；状态区显示成功/失败 Case 数，不显示设计种子或 Run 批次种子。
- **Histogram**：当前目标最终值直方图。使用确定性的 bin 数（默认 20，可按样本量限制），展示计数；所有样本同值时使用单 bin，不制造零宽区间。
- **Box plot**：使用与直方图相同的样本，箱体为 P25–P75、箱内中线为 P50，whiskers 为 P05–P95；不是示意外框或第二套统计口径。
- **Time bands**：当前目标的均值、P50 和 P05–P95 分位数带，X 为时间；只有有效样本的时间点参与，支持查看实际 count 和诊断。外层 P05–P95、内层 P25–P75、中间 P50 实线和 Mean 虚线，不把分位数带称为置信区间，也不默认使用极值包络。

结果只读，不自动创建画布 Chart、命名 Run 或修改 Document。配置在本期不写入 QDS。为保持通用执行器及不可变结果语义，对话框打开期间保留完整 Case/Run 和分布样本，不为此引入流式投影或另一套结果表示；关闭对话框时释放实验 Case、完整 Run 与分布结果并清空结果显示，轻量参数配置保留，reset 时同样清空。

### 6.1 CSV 导出

有至少一个已执行 Case 时启用 **Export...**。用户选择一个基准 CSV 文件名，I/O 层在同一目录生成 `<base>-cases.csv`、`<base>-summary.csv`、`<base>-time-bands.csv`；默认基准名为 `monte-carlo.csv`。UI 只负责文件选择、调用和诊断，不在对话框拼接 CSV。

- 执行时冻结 ExperimentSpec，并与结果共同保留；结果聚合和导出使用该快照，用户事后修改但未重新运行的配置不影响当前结果。
- Cases 为宽表：`case_index,status,parameter:<nameKey>...,target:<nameKey>...`，每行一个 Case，包含全部实验参数和目标最终值。失败 Case 的状态为 `failed`，不可用的目标值留空，不写伪零值。
- Summary 每个目标一行，包含 nameKey、显示名、单位、count、mean、sample stddev、standard error、min、P05/P25/P50/P75/P95 和 max。
- Time bands 为长表：`target,time,count,mean,p05,p25,p50,p75,p95`，仅包含有效分布结果。
- CSV 使用 UTF-8、CRLF、标准逗号/双引号/换行转义和 17 位有效数字。每个文件分别用 QSaveFile 原子替换；多文件之间不承诺事务，失败时报告具体文件，已成功文件保留。
- 首版不导出每个 Case 的完整时间序列。导出不会复制到 RunCatalog，不改变 Document；关闭对话框后结果释放，不能再导出。

## 7. 测试

- Core：固定种子矩阵、统计均值/方差/极值/分位数、N=1、同值、插值端点、时间并集、提前终止、NA/非有限、空集合。
- Controller/UI：默认 N=50000、参数与目标勾选、非法配置、无基准 Run、单 Case 失败、进度总量与节流、取消、重复 Start、reset 和销毁顺序。
- 结果：Summary 数值、直方图单/多 bin、分位数带、目标切换不重跑、失败诊断、没有部分分布、没有基准 Run。
- I/O：三类 CSV 的表头、行数、数值、失败 Case 空值、Unicode/逗号/双引号/换行转义、覆盖写入和打开失败；UI 在无结果时禁用导出，有结果时启用，关闭后再次禁用。
- 隔离：普通 Run/RunCatalog/Live/Document 修订不被实验改变，实验不改变 lastRun 或现有图例。

## 8. Profile

扩展 `profile-experiment` 的 Monte Carlo 场景，使用固定小模型和固定种子：

- 分开记录矩阵、N 个 Case、聚合统计和 UI 通知次数；总量为 N，不执行基准 Run。
- 覆盖 N=50000，记录总耗时、归一化耗时、分配、进度通知数和 checksum。
- 审查 Run/时间序列复制、重复排序、无效进度通知和重复分布重建；不根据墙钟直接增加缓存或并发 Runner。
- profile 前台运行 Release，完成后执行 Release 后 Debug 全量回归。
