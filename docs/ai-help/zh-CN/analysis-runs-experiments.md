# 运行、假设分析、蒙特卡洛与敏感性

## 普通运行与假设分析

`run_simulation` 可运行未保存模型。可选设置、`parameterValues`、`lookupChoices`、`randomSeed`、`assertionsEnabled` 和 `targets` 属于不可变请求，不修改 QDS 或未保存状态。成功完成的运行具有不透明 `runId`。

`list_runs` 查看状态/过期身份，`describe_run` 查看元数据和输入，`get_run_series` 分页读取标量/数组结果。不再需要时删除结果。过期运行保留历史价值，但不是当前模型事实；取消不发布部分运行。

假设分析只改变研究输入，保持积分方法、时间步、保存间隔、外部数据和随机种子一致。单个确定性运行不能代替分布分析。

## 蒙特卡洛

蒙特卡洛对不确定模型参数抽样并计算输出分布。`sampleCount` 是总案例数，不是每个参数各自样本数，也不额外执行基准案例。模型含随机公式时，零声明参数也可执行。

使用 QDS 蒙特卡洛设置或请求覆盖 settings、sampleCount、designSeed、runSeed、targets。数值参数可固定或独立抽样，查表参数可 Fixed 或 Weighted Choices。抽样器不推断相关性或联合分布，依赖应在模型方程中显式表达。

`summaries` 提供终值数量、均值、标准差/标准误、极值和分位数；`describe_monte_carlo` 提供目标时间带；`get_monte_carlo_cases` 分页读取实际输入、查表选择、种子和状态。固定设计/运行种子可复现同一配置。

分位数带描述模拟输出分布，不是拟合参数的置信区间。失败案例保持失败，不能当成零；解释时保留成功/失败数量和问题。

## 敏感性

`run_sensitivity` 需要显式 targets。数值参数按范围执行 lower/upper 扰动；查表模型参数逐非基准备选表建立分类情景，不虚构数值上下界。

结果包含五种时间序列指标、数值行、分类 choiceBars/scenarios 和 runCount。`describe_sensitivity` 只读保存结果，不重跑。适用时使用共享随机批次种子隔离参数效应。应比较相关指标和情景标签，不能把分类选择当作数值均值。

`workforce-inventory.qds` 演示数值实验，`lookup-demand.qds` 演示分类情景，`demand-distributions.qds` 演示表格分布。
