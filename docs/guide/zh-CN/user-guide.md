---
title: "知常仿真用户指南"
lang: zh-CN
---

# 知常仿真用户指南

知常仿真用于系统动力学建模与仿真。本指南直接使用安装目录 `examples` 中的正式模型。如果浏览器没有把 QDS 交给应用，请通过 **文件 → 打开** 打开链接模型；使用 **模拟 → Run** 执行普通 Run；方程与计算语义见 **帮助 → 建模语言参考**。

## 1. 第一个模型与结果

从 [teacup.qds](../../examples/teacup.qds) 开始。模型描述热茶向室温散热，同时加热器持续补偿热量。

1. 打开模型并 Run，画布 Chart 显示温度随时间变化。
2. 开启 **Live simulation**，在 Parameter Panel 调整 `Characteristic Time`、`Room Temperature`、`Teacup Temperature` 初值或 `Heating Rate`，每次输入变化都会从初始时间重算曲线。
3. 点击 **Take snapshot**，把当前实时结果保存为命名 Run。
4. 在 **Simulation settings → Integration Method** 比较 Euler 与 RK4，保持输入和时间步一致。

Run 是不可变历史结果。为下一次运行修改参数不会改写既有 Run。Model Parameter 数值变化复用执行 Plan；结构或非参数定义变化可能使旧 Run 过期。

## 2. 建立 Stock–Flow 模型

使用绘图工具栏创建 Stock、Variable、Flow、Cloud 和 Connector。双击语义元素编辑名称与公式。Stock 具有初始方程并累积流入减流出；Flow 具有流量方程；Cloud 表示无限源或汇。

- 使用 **编辑 → 撤销/重做** 恢复编辑操作。
- **Check Model** 检查缺失方程、未知引用、非法结构以及图–公式一致性。
- **Units Check** 提供量纲诊断，不会隐式换算数值。
- Connector 表达因果结构。连接存在但目标公式没有对应依赖时给出警告；公式依赖存在但缺少 Connector 时给出较低级别 Note。

完整工作保存为 `.qds`。XMILE 和兼容 MDL 是交换格式，QDS 才保存完整模型、布局和工作区。

## 3. 反馈、情景与多 Run

打开 [workforce-inventory.qds](../../examples/workforce-inventory.qds)。第 20 个月销售从 100 增至 150，库存和劳动力通过生产、招聘反馈逐步调整，而不是瞬时跳变。

1. Run 后观察 `Inventory` 与 `Workforce`。
2. 切换 Default 和 Analysis View。View 保存同一定义的投影，不复制模型。
3. 用不同 Model Parameters 创建 Run。在 Run 列表对 Current Run 执行 **Apply Model Parameters from Run**，只把参数写回模型，不自动开始新 Run。
4. **Compare Parameters** 并列显示所选 Current Run 的参数；Outdated/Unknown Run 保留身份但不提供可比较值。
5. 在模型菜单使用 **Causes Tree**、**Uses Tree**、**Causal Chain**、**Loop Analysis** 和 **Units Check**。
6. **Causes Strip** 在共享时间轴上比较结果与直接原因。

[lookup-demand.qds](../../examples/lookup-demand.qds) 提供命名 Lookup 备选表。在 Model Parameters 页或画布 ComboBox 将 `Demand Curve` 在 Base 与 High 间切换。TIME=2.5、10 时，Base 分别为 30、100，High 分别为 50、120。命名 Run 和 Snapshot 同时保存数值与 Lookup 输入。

## 4. 交互式研究

Live 在参数变化后重算完整轨迹；Interactive 则允许在逐步执行中查看、修改当前标量值。

在 `workforce-inventory.qds` 中：

1. 启动 **Interactive simulation**。
2. 修改当前标量值，用 Forward/Backward 检查分支。
3. 使用 **Hold/Unhold** 固定当前值或恢复公式。
4. 查看 **Edit history**，在终点保存 Snapshot。

交互编辑是对当前轨迹的干预，不等于修改模型定义，也不同于为下一次普通 Run 准备 Model Parameter。

## 5. Monte Carlo 分布分析

Monte Carlo 对不确定 Model Parameters 抽样，计算目标输出的分布。样本数是一次实验的总 Case 数，不是每个参数各自的样本数，也不额外执行基准 Case。

- `workforce-inventory.qds` 保存了 200 Case：productivity 使用均匀分布，inventory coverage 使用截断正态分布。
- [demand-distributions.qds](../../examples/demand-distributions.qds) 中 Base Demand 使用 ECDF，Contract Demand 使用 Frequency Table，Custom Demand 使用 Piecewise PDF；分布可使用内联表或模型 Lookup。
- `lookup-demand.qds` 中 Demand Curve 使用权重 3/1 的 Base/High 加权选择。

打开 **Monte Carlo...**，选择目标并查看 Summary、Histogram、Box plot 和 Time bands。分位数带描述模拟输出分布，不是拟合参数的置信区间。失败 Case 保持失败，不能当成零。固定 design/run seed 可复现同一配置。

## 6. Sensitivity 分析

选择一个或多个结果目标，启动 **Sensitivity to all...**。数值参数执行 lower/upper 扰动；Lookup Model Parameter 则逐非基准备选表建立分类情景，不虚构数值上下界。

使用 `lookup-demand.qds` 对照 Demand Scale 数值行与 Demand Curve 分类情景。适用时全部情景共享随机批次种子。报告提供多种时间序列指标，切换显示指标不会重跑实验。

## 7. Assertions 与合法行为

打开 [assertion-checking.qds](../../examples/assertion-checking.qds)。

1. 开启 **Assertion Checking**，保持默认 Demand 运行，模型正常完成。
2. 将 Demand 提高到 20 再运行，Conditional Assertion 被违反，Run 以失败结束。
3. 在 Model Check 诊断中定位相关元素或断言。
4. 在 Definition Editor 编辑元素 Boundary Check，在 Model 面板编辑 Conditional Assertions。

Boundary Check 限定元素合法值；Conditional Assertion 组合 precondition 与 consequences。检查开关可关闭，但关闭不会删除或改写断言定义。

## 8. 外部与派生 Data

保持 [external-sales.qds](../../examples/external-sales.qds) 与 [external-sales.csv](../../examples/external-sales.csv) 的相对位置。Raw 方式下，TIME=0…4 的 `Observed Sales` 为 100、120、NA、150、170；Interpolate 会在 TIME=2 补为 135。

将 Sales Scale 改为 2 并重新 Run，`Scaled Sales` 为 200、240、NA、300、340。派生 Data 在新 Run 初始化时计算，不改写源 CSV 或历史 Run。新分析读取外部文件，同一分析内各 Case 共享该输入。

## 9. 延迟与平滑

打开 [supply-chain.qds](../../examples/supply-chain.qds)。订单在 TIME=5 从 100 升至 150，生产经 `DELAY1(...,3)` 响应，出货经 `SMOOTH(...,2)` 平滑。生产连续接近新订单率，而不是在 TIME=8 瞬时跳变。

比较时间常数、Euler/RK4 和 TIME STEP，保持业务输入一致。Delay/Smooth 保存 Run 状态，不是普通代数缩放函数。

## 10. 数组、分配与矩阵

### 市场分配

[market-allocation.qds](../../examples/market-allocation.qds) 比较 `ALLOC P` + `MARKETP` 与 `ALLOCATE BY PRIORITY` 在 Boston、Dayton、Fresno 的分配。最终需求和出货均为 9。函数约定要求时，最后一维是分配维。

### 排序与排名

[array-operations.qds](../../examples/array-operations.qds) 排序五家公司收入。升序为 2500、3000、5000、6000、8000，降序为其逆序；演示 `VECTOR SORT ORDER`、`VECTOR RANK` 和 `VECTOR REORDER`。

### 逆矩阵

[matrix-analysis.qds](../../examples/matrix-analysis.qds) 包含单批与多批逆矩阵。`[[4,7],[2,6]]` 的逆矩阵按逻辑行主序为 `0.6, -0.7, -0.2, 0.4`。

数组结果是真正的多元素值，不能把首个显示值当成完整数组。

## 11. 财务函数

[financial-investment.qds](../../examples/financial-investment.qds) 演示 NPV、NPVE 与 INTERNAL RATE OF RETURN。TIME STEP 和 SAVEPER 均为 1 年，与财期口径一致，`Investment Return` 初值为 0.2。

[asset-depreciation.qds](../../examples/asset-depreciation.qds) 使用 0.4、0.15、0.15、0.15、0.15 的五期计划。TIME=0、12 的折旧为 0.4、0.55。财务函数采用明确财期协议，不是通用连续时间利息公式。

## 12. 宏

打开 [macro-reporting.qds](../../examples/macro-reporting.qds)。`Summarize` 宏同时返回 A/B/C 三条产线的总产量、最小值和最大值，预期为 60、10、30。

在 **Model 面板 → Macros** 编辑。参数、局部方程、输出和默认值在编译期静态展开；直接/间接递归宏会被拒绝。宏变化要求下一次 Run 使用新 Plan，不改写历史 Run。

## 13. 代数系统与求根

打开 [market-equilibrium.qds](../../examples/market-equilibrium.qds)。`SIMULTANEOUS` 求解相互依赖的市场价格组，`FIND ZERO` 搜索使产能残差为零的解。预期 Market Price=2、Sales Capacity=3、Capacity Residual=0。

求解器具有明确依赖和纯度约束，任意循环公式并不自动可解。非法嵌套、状态副作用、不收敛或参数错误诊断必须保留，不能通过删除场景绕过。

## 14. Run、文件与复现

- Run 独立保存在配置的结果目录，QDS 保存模型、布局和工作区。
- **Manage Runs...** 管理加载、卸载、改名和目录记录，不把结果嵌入 QDS。
- 比较时对齐积分方法、TIME STEP、SAVEPER、外部数据和随机种子。
- 固定 NOISE SEED 可复现未改变的普通 Run；非零独立 Stream ID 隔离随机子序列。
- Outdated Run 仍有历史价值，但不能当作当前模型结果。

## 15. 离线帮助与示例

**帮助 → 用户指南**（F1）打开本指南；**帮助 → 建模语言参考** 打开完整手册。二者按当前已生效界面语言读取应用旁本地文件。`skills` 目录提供可选 AI 建模 Agent Skill，GUI 使用不依赖该 skill。
