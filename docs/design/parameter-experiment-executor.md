# 参数实验执行器设计

状态：执行器已实现；参数扫描 UI 详细设计见 [参数扫描 UI 设计](parameter-experiment-ui.md)，待评审；分布计算的聚合统计与 UI 为后续独立功能。总体协议见 [参数扫描、分布计算与优化设计](parameter-experiments.md)。

## 1. 分阶段边界

执行器与 UI 分开实施。第一阶段只交付 Core/Controller、单元测试和 profile；第二阶段才接参数对话框和结果视图。UI 不参与矩阵生成、数值摘要或错误判断。

执行流程固定为：

```text
ExperimentSpec
  → 参数与目标校验
  → ExperimentMatrix（仅值和名称）
  → 确定性模式先执行一次基准 Run；Monte Carlo/LHS 不执行基准 Run
  → 逐 Case Run
  → 按目标计算摘要
  → 发布不可变 ExperimentResult
```

矩阵生成与 Run 执行必须是可分别测试的函数/模块。UI 可以预览同一个矩阵及其 Run 数，但不能自行拼接参数值。

## 2. 公开 Core 类型

建议放在 `core/experiment/Experiment.h`，不暴露 Document、ExpandedModel、PlanData 或 EntityId。

```cpp
enum class ExperimentMode {
    Independent,
    Cartesian,
    MonteCarlo,
    LatinHypercube
};

using ParameterValues = QVector<double>;
using ParameterSource = std::variant<SimulationRange, ParameterValues>;

struct ExperimentParameter {
    QString nameKey;
    QString displayName;
    ParameterSource source;
};

struct ExperimentSpec {
    ExperimentMode mode = ExperimentMode::Independent;
    QVector<ExperimentParameter> parameters;
    QStringList targets;
    int sampleCount = 0;
    std::optional<quint32> designSeed;
    std::optional<quint32> runSeed;
};

struct ExperimentMatrix {
    QVector<SimulationInputValues> cases;
    std::optional<quint32> designSeed;
};
```

约束：

- `ExperimentParameter` 只描述用户输入；实际序列由矩阵生成器产生，不设置“用户值”和“实际值”两套可写状态。
- `SimulationRange` 用于确定性 Range；采样模式只读取 minimum/maximum，step 不参与采样。自定义列表不进入采样模式。
- `ExperimentMatrix::cases` 的每一项都是该 Case 的完整 `nameKey→double` 输入表，包含未扰动 Literal，避免执行阶段再猜基准值。
- `sampleCount` 仅 Monte Carlo/LHS 使用且必须大于零；确定性模式忽略 UI 的样本数字段，但 Core 校验要求其为零，防止错误调用被静默接受。
- `designSeed` 仅采样模式使用；结果保存实际使用的种子。确定性模式不生成无意义的设计种子。
- `runSeed` 仅用于调用方显式指定 Monte Carlo 批次种子；当前 UI 留空，每次执行自动生成新值。MC 不读取 Document/Plan 的 NOISE SEED，QDS 不保存该配置。

## 3. 校验和矩阵生成

矩阵生成入口只依赖 Spec 和当前 Literal 基准值：

```cpp
ExperimentMatrix buildExperimentMatrix(const ExperimentSpec &spec,
    const SimulationInputValues &baseValues);
```

校验失败需要返回带错误码的值结果，例如 `ExperimentMatrixResult {matrix, issues}`，不直接抛到 UI，也不以空矩阵冒充成功。

校验顺序：

1. Monte Carlo 允许参数集合为空；Independent/Cartesian/LHS 仍要求参数非空。所有模式均要求已有参数的 nameKey 非空且定义不重复；重复定义明确报错，不合并。
2. 每个参数必须存在于 Plan 且满足 `isScalarLiteralVariable(nameKey)`。该 Plan 校验由执行编排入口完成，矩阵纯函数不需要 ExpandedModel。
3. 基准值必须包含全部所需 Literal 且全部有限。
4. Range/List/采样字段必须符合当前模式；自定义值为空、NA 或非有限值立即拒绝。
5. 目标去重并保持请求顺序；目标必须为具有标量输出的 Stock/Variable/Flow。

生成规则：

- Independent 按参数声明顺序、参数值顺序追加 Case，每个 Case 只修改当前参数。
- Cartesian 首参数最慢、末参数最快；在分配前检查 Case 数和容器下标溢出。生成过程中支持协作式取消，不能只等整个矩阵完成后响应。
- Monte Carlo 使用设计种子依次生成每个 Case 的每个参数值，固定循环顺序，不使用哈希遍历。
- LHS 对每个参数先生成 N 个分层值，再做独立随机排列；参数处理顺序和 MT19937 调用顺序固定。
- Range 的最后一个短区间仍包含 maximum；实现时必须用整数序号和明确容差，禁止无限累加浮点值。
- 确定性 List 中的重复值只保留首次出现；随机样本行不去重。

## 4. Run 编排

建议使用同步 Core 入口：

```cpp
ExperimentResult evaluateExperiment(const SimulationPlan &plan, const ExperimentSpec &spec,
    const SimulationInputValues &baseValues,
    const SimulationRunner::Cancellation &cancelled = {});
```

内部职责拆分，而不是把全流程写进一个函数：

1. 校验 Plan、目标和参数。
2. 生成 ExperimentMatrix。
3. 确定性模式用同一 `runSeed` 执行基准 Run；Monte Carlo/LHS 不执行基准 Run。
4. Independent/Cartesian/LHS 对每个 Case 调用 `SimulationRunner(plan, caseValues, runSeed)`；Monte Carlo 按 [零参数与逐 Case 种子设计](random-analysis-inputs.md) 选择实际 `caseRunSeed`：默认逐 Case 调用系统随机源，显式指定批次种子时使用独立 MT19937 序列，再调用 `SimulationRunner(plan, caseValues, caseRunSeed)`。
5. 对每个成功 Run 计算目标摘要。
6. 一次性发布结果。

规则：

- 一次批次只使用一个 Plan；目标增加不增加 Run 数。
- 每个 Run 有独立状态、随机流和取消检查；Case 不共享 VariableArena 或历史状态。Monte Carlo 的独立 Case 使用不同的派生种子；其余实验使用共同批次种子。
- 批次种子不修改 Plan/Document 的种子设置；Monte Carlo 的实际 `caseRunSeed` 随各 Case 保存，批次 `runSeed` 继续随 Result 保存。
- Case 不需要普通 named-run 的 RunId；以稳定的零基 `caseIndex` 标识，显示编号由 UI 生成。
- 确定性模式的基准 Run 失败时不执行 Case；Monte Carlo/LHS 没有基准 Run 和对应的提前停止语义。
- 单个 Case 失败后记录实际输入和诊断，继续其它独立 Case；最终批次状态为 Failed，已成功 Case 仍可查看，不把失败结果写成零或跳过该行。
- 全局取消状态为 Cancelled，首版不发布一个看似完整的部分矩阵。取消/reset/关闭期间不发布到新一代会话。

## 5. 结果与摘要

```text
ExperimentResult
├─ status / issues
├─ baseline：shared_ptr<const SimulationRun>
├─ cases：QVector<ExperimentCase>
├─ runCount / designSeed / runSeed
└─ summaries：caseIndex + target nameKey → TargetSummary

ExperimentCase
├─ caseIndex
├─ values：nameKey → 实际参数值
├─ caseRunSeed：Monte Carlo 实际种子；其它模式为共同批次种子
├─ run：shared_ptr<const SimulationRun>
└─ status / issues

TargetSummary
├─ finalValue / averageValue
├─ minimum / maximum
└─ finalDifference / averageDifference（相对基准）
```

- 只对标量序列计算摘要；空序列、NA 或非有限结果明确失败，不跳过样本。
- Average 继续使用全部保存样本的算术平均，不在本模块另造时间积分定义。
- Difference 使用 `case-base`，保留符号；不需要百分比时不得擅自除基准值。
- Run 本身保存完整时间序列和全部 Literal 输入，摘要只是可重建的只读投影，不成为第二套可写结果。
- Result 发布后不可变；Case、Run 和摘要均不持有 Document/Plan 指针。

## 6. Controller 集成

`SimulationController` 复用现有 Plan 缓存、当前 Literal 快照、QThread、原子取消和 generation，但不要求三类任务共用一个请求载荷或请求函数。

使用分离的不可变请求和 Worker 入口：

```text
OrdinaryRunRequest  → 普通 Runner → runTerminated
SensitivityRequest  → evaluateSensitivity() → sensitivityTerminated
ExperimentRequest   → evaluateExperiment() → experimentTerminated
```

- 每个请求只保存自身所需输入。普通 namedRun 元数据只属于 OrdinaryRunRequest；Sensitivity/Experiment 不携带 runName、普通 Run 覆盖标志或 named-run Causes。
- Controller 只共享 Plan 缓存、线程创建、取消、generation、busy/lock、reset 和销毁辅助逻辑，不为共享线程而引入 variant 或多余字段。
- 同一时刻仍只允许一个活动任务；新任务必须等待旧 Worker 完全退出，过期回调不得修改新会话。
- Controller 新增独立 `experimentTerminated` 信号和 `startExperiment()` 入口。实验不修改 `lastRun()`、`lastRunName()` 或 namedRuns。

## 7. UI 第二阶段边界

UI 的可实施详细设计见 [参数扫描 UI 设计](parameter-experiment-ui.md)；本节只保留执行器对 UI 的约束：

- 参数对话框只产生 ExperimentSpec，并调用同一矩阵生成器预览序列和 Run 数。
- 结果视图只选择 Case/target、显示摘要和已有 Run 图表/表格，不重算指标。
- 切换参数或结果选择不触发 Run；只有显式 Start 创建新批次。
- UI 可以分独立参数页和采样页，但不能因此复制两套参数校验或执行逻辑。

## 8. 测试与 profile

第一阶段必须有：

- 矩阵黄金测试：Independent/Cartesian 顺序、Range 端点、List 去重、Monte Carlo 固定种子、LHS 分层与排列。
- 校验：重复/缺失/非 Literal 参数、非法 Range、空 List、NA/Inf、样本数、目标和规模溢出。
- 执行：基准值、Case 输入、Run 数、摘要、Case 失败继续、基准失败停止、取消和 reset/销毁。
- 集成：Plan 只编译一次、普通 lastRun/namedRuns 不变；确定性/LHS 含随机模型共用 Run 种子，Monte Carlo 逐 Case 种子符合黄金向量且可复现；结果在 Document 销毁后仍有效。
- 同 Plan 目标增加不改变 Run 数；切换 Case/目标属于 UI 阶段测试。
- profile 分别记录矩阵生成、基准/Case Run 和摘要计算，不用 inclusive 相加冒充 self-time；记录 Case 数、样本数、目标数和 checksum。
- profile 一律前台运行 Release；完成后执行 Release 后 Debug 全量回归。
