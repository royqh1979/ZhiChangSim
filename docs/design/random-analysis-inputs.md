# 随机分析输入与零参数 Monte Carlo 设计

状态：后续功能设计待评审；不属于 Model Parameter 术语重构。本文记录零参数 Monte Carlo、内部随机性和敏感性分析的职责边界。

## 1. 零参数 Monte Carlo

Monte Carlo 的目标可以是只研究模型内部随机函数产生的分布，不要求用户声明或采样任何 Model Parameter。

```text
参数集合为空
+ 模型内部包含随机函数或随机状态
+ 目标变量存在
+ N 个独立 Case
→ 计算目标的分布、统计摘要和时间分位数带
```

- `ExperimentSpec.parameters` 在 Monte Carlo/LHS 中允许为空；矩阵仍有 N 个 Case，每个 Case 包含完整固定输入。
- 不生成伪参数，不执行基准 Run，不因为参数表为空而禁用 Start。
- 参数为空且模型没有内部随机性时也允许执行，但结果自然可能为确定值；不额外增加“模型必须含随机函数”的隐式校验。
- 目标、样本数、进度、取消、失败隔离、结果页和 CSV 导出规则与有参数 Monte Carlo 相同。
- 固定输入仍需完整；零参数不等于输入值表可以缺失当前模型的 Literal。

当前实现缺口已确认：`validateCommon()` 以 `missing-experiment-parameter` 拒绝空参数集合，需要按上述语义调整。

## 2. 每个 Case 的随机种子

只删除参数校验仍不足以形成正确分布。当前 Runner 的 `runSeed` 对全部 Case 相同；在零参数模型中，这会使内部随机输出逐 Case 完全重复。

Monte Carlo 应采用：

```text
design seed：生成参数矩阵
batch run seed：标识整个批次
case run seed：由 batch run seed + caseIndex 确定性派生
```

- 每个 Case 使用独立、确定可复现的实际随机种子，不能使用墙钟时间。
- 派生规则和 Case 序号固定；同一个批次重跑得到逐 Case 相同结果。
- `ExperimentCase` 保存实际 case run seed；Result 继续保存批次种子。导出需要复现 Case 时包含该值。
- 参数矩阵与模型内部随机流分别使用 design/run 种子，既不共享引擎，也不依赖哈希遍历顺序。
- Sensitivity 的 Base/lower/upper 继续使用共同随机种子，用于隔离被扰动参数的效应；不能复用 Monte Carlo 的逐 Case 独立种子规则。
- 普通 Run 与 Live 的既有种子语义不变。
- 既有“所有 Case 共用 Run 种子”的测试只适用于需要共同随机数的对照场景，不能用来证明 Monte Carlo 分布正确；新增逐 Case 复现和非退化分布断言。

具体派生算法在实施前补充为可测试的固定规则，并保留黄金 Case 种子/输出；不得用随机选择或当前时间填充。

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
- 零参数 + 固定输入 Literal：每个 Case 使用完整当前值，不丢 Stock 初值或 Constant Flow。
- 有参数 + 内部随机：参数矩阵与随机流分别复现，caseIndex 顺序改变不会错配种子。
- 空参数不错误修改 namedRuns、lastRun 或当前 Document。
- Sensitivity 随机 target 的共同种子对照；内部随机变量不自动成为 parameter。
- 非法目标、空目标、取消、Worker reset/销毁和 CSV 导出仍按既有规则。

Profile 使用相同模型、样本数、目标和步数，对修改前后 Monte Carlo 记录矩阵生成、Case Run、统计和内存/分配计数；检查新增种子派生没有重复编译、复制整条序列或引入异常积分回退。性能结论与同场景 checksum/分布摘要同时记录。

## 5. 实施边界

该功能独立分支、独立评审和提交。先完成术语重构并审核，再处理零参数与 Case 随机种子；不得在本次重构中顺带修改实验语义。
