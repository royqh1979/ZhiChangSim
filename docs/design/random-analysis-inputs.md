# 随机分析输入与零参数 Monte Carlo 设计

状态：零参数 Monte Carlo 与逐 Case 随机种子设计已定稿并已实现；敏感性部分仅记录结论。本文记录零参数 Monte Carlo、内部随机性和敏感性分析的职责边界。

## 1. 零参数 Monte Carlo

Monte Carlo 的目标可以是只研究模型内部随机函数产生的分布，不要求用户声明或采样任何 Model Parameter。

```text
参数集合为空
+ 模型内部包含随机函数或随机状态
+ 目标变量存在
+ N 个独立 Case
→ 计算目标的分布、统计摘要和时间分位数带
```

- 仅 `ExperimentMode::MonteCarlo` 的 `ExperimentSpec.parameters` 允许为空；矩阵仍有 N 个 Case，每个 Case 包含完整Literal 值。Independent/Cartesian/LHS 的现有空参数校验不变，零参数 LHS 不属于本功能。
- 不生成伪参数，不执行基准 Run，不因为参数表为空而禁用 Start。
- 参数为空且模型没有内部随机性时也允许执行，但结果自然可能为确定值；不额外增加“模型必须含随机函数”的隐式校验。
- 目标、样本数、进度、取消、失败隔离、结果页和 CSV 导出规则与有参数 Monte Carlo 相同。
- Literal 值仍需完整；零参数不等于输入值表可以缺失当前模型的 Literal。

当前实现缺口已确认：`validateCommon()` 以 `missing-experiment-parameter` 拒绝空参数集合，需要按上述语义调整。

## 2. 每个 Case 的随机种子

只删除参数校验仍不足以形成正确分布。当前 Runner 的 `runSeed` 对全部 Case 相同；在零参数模型中，这会使内部随机输出逐 Case 完全重复。

Monte Carlo 采用三个不同职责的值：

```text
design seed：生成参数矩阵
batch run seed：标识整个批次，或在显式复现模式下驱动 Case 种子序列
case run seed：每个 Case 实际使用的随机种子
```

`ExperimentSpec` 增加可选 `runSeed`，只供调用方显式指定 MC 批次种子；当前 UI 始终留空。MC 不读取 `plan.noiseSeed()`，NOISE SEED 只保持普通 Run/Live 等既有语义，也不作为 MC 的隐式固定种子。参数矩阵和模型 Case 种子使用不同的引擎或系统随机调用，不共享状态。

**默认模式：尽可能随机。** 未指定 `ExperimentSpec::runSeed` 时，批次种子以及每个 Case 的种子分别通过 `QRandomGenerator::system()` 从操作系统随机源获取；Case 种子不是批次种子的哈希或派生值，各次调用之间没有由本功能建立的确定性关联。每次 Start、每个 Case 都获得新种子，失败 Case 的实际种子也保留。系统随机源只负责生成种子，Run 内部仍使用现有具名 MT19937 随机流。

**显式复现模式：确定性序列。** 指定 `ExperimentSpec::runSeed` 后，以该值构造只用于本批次的 `std::mt19937 caseSeedEngine`，按零基 `caseIndex` 顺序每次调用 `caseSeedEngine()` 产生一个实际 Case 种子。该引擎不用于参数矩阵，也不与模型内部随机流共享。固定批次种子得到固定 Case 种子序列；按任意顺序读取结果时，都可以用各 Case 保存的实际种子单独复现，不依赖哈希遍历或再次调用系统随机源。黄金向量为：批次种子 `123456` 时，Case 0/1/2/3 的实际种子依次为 `545331265 / 2211535594 / 4152021490 / 3857419313`。

- `ExperimentCase` 新增不可变结果字段 `caseRunSeed`；`ExperimentResult::runSeed` 继续只表示批次种子。取消仍清除所有部分 Case。默认模式下批次种子本身不足以重算全部 Case 种子，完整批次复现使用已保存的逐 Case 种子；显式复现模式则可以由批次种子和 Case 顺序重建。
- Cases CSV 在 `case_index,status` 后增加 `case_run_seed`。Summary/Time bands 不增加重复种子列，界面不新增种子控件或状态文本，QDS 不持久化结果种子。
- Independent/Cartesian/LHS 的基准和 Case 继续使用既有共同批次种子；Sensitivity 的 Base/lower/upper 也继续使用共同随机种子，用于隔离被扰动参数的效应。普通 Run、Live 和 Interactive 的种子语义不变。
- 既有“所有 Case 共用 Run 种子”的测试改为验证确定性/LHS 对照或新的 Monte Carlo 逐 Case 规则，不能再用共同随机输出证明 Monte Carlo 分布正确。

## 3. 内部随机变量与 Sensitivity

### 3.1 随机变量作为 target

**有必要且已经符合现有目标模型。** 无维度 Stock、Variable、Flow 即使包含随机公式，也可以作为 Sensitivity 的被观察目标：

- Base、lower、upper 使用共同随机种子。
- 比较同一随机实现下不同输入参数的结果。
- 指标仍按当前时间序列协议计算，不把随机噪声误当作参数效应。

需要固定随机种子的回归用例验证：目标含随机函数时，lower/upper 确实只由被扰动参数变化引起。

### 3.2 随机变量作为 parameter

**不应仅因公式含随机函数就自动纳入敏感性参数。** 随机变量是随机输出，不天然是独立输入；对其输出做数值扰动通常没有清晰的因果解释。

如果公式表达的是外生随机输入，推荐显式声明为 Model Parameter，再配置 Range/Distribution。尤其是公式不依赖其它变量时，通常可以将它直接作为外部参数，语义最清楚。

如果公式同时依赖其它内部变量，应先判断是否混合了外生输入与内部计算；必要时拆成独立输入和派生公式，而不是自动把内部随机结果当成参数。

因此：

- Sensitivity 不自动包含所有内部随机变量作为扰动项。
- 随机目标可以参与 Sensitivity。
- 真正外生随机输入通过 Model Parameter 显式声明。
- 需要研究随机分布本身时优先使用 Monte Carlo，而不是扰动随机变量的输出。

## 4. 测试与 profile

至少覆盖：

- 零参数 + 内部随机模型：N 个 Case、无基准 Run、结果分布非退化、固定批次可逐 Case 复现。
- 零参数 + 纯确定模型：合法执行，统计摘要与曲线保持确定值。
- 零参数 + Literal 值 Literal：每个 Case 使用完整当前值，不丢 Stock 初值或 Constant Flow。
- 有参数 + 内部随机：参数矩阵与随机流分别复现，caseIndex 顺序改变不会错配种子。
- 空参数不错误修改 namedRuns、lastRun 或当前 Document。
- Sensitivity 随机 target 的共同种子对照；内部随机变量不自动成为 parameter。
- 非法目标、空目标、取消、Worker reset/销毁和 CSV 导出仍按既有规则；参数表为 0 行时 UI 的 Start 可直接执行，Cases CSV 包含逐 Case 种子。

Profile 使用相同模型、样本数、目标和步数：先用修改前可运行的有参数 Monte Carlo 场景建立基线，修改后复测矩阵生成、Case Run、统计和内存/分配计数；再增加零参数内部随机场景验证 N 个非重复 Case。检查新增种子派生没有重复编译、复制整条序列或引入异常积分回退。性能结论与同场景 checksum/分布摘要同时记录。

## 5. 实施边界

该功能独立分支、独立评审和提交。先完成术语重构并审核，再处理零参数与 Case 随机种子；不得在本次重构中顺带修改实验语义。
