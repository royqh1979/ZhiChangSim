# ZhiChangSim 示例模型

这些模型用于实际试验主要功能和辅助调试。通过 **File → Open** 打开对应 `.qds`。定量模型使用 **Simulation → Run**，纯 CLD 示例使用 **Model → Loop Analysis** 分析草图结构，不需要运行仿真。Run 默认自动保存到模型伴生目录；可用 **Simulation → Manage Runs...** 管理、卸载或重新载入。

每个定量示例都可以直接运行。涉及交互的操作会先说明入口和预期现象；数组示例的逐元素结果查看仍受当前数组结果 UI 限制，但模型会真实编译和执行，自动化验收检查其完整数组结果。定性 CLD 示例则验收连接极性、延迟、环标记、QDS 往返和草图回路分析。

## 1. Teacup：冷却、加热与参数控制

文件：`teacup.qds`

### 业务背景

一杯热茶在室温环境中散热。`Teacup Temperature` 是茶汤温度，`Heat Loss to Room` 与室温差成反比于 `Characteristic Time`。模型另外加入恒定 `Heating Rate`，表示加热器持续补偿热量损失。

### 可试验功能

- 三类 Model Parameters：Variable 数值、Stock 初值和 Constant Flow。
- 元素 Slider、集中 Parameter Panel、Canvas Chart。
- Live simulation、Snapshot、Euler/RK4 和单位语义。

### 操作与预期

1. 直接 Run，Chart 显示茶汤温度随时间变化。
2. 开启 **Live simulation**，在画布下方 Parameter Panel 调整 `Characteristic Time`、`Room Temperature`、`Teacup Temperature` 初值或 `Heating Rate`；曲线随最新输入重新计算。
3. 点击 **Take snapshot**，把当前实时结果保存为命名 Run。
4. 在 **Simulation settings → Integration Method** 切换 Euler 和 RK4，比较相同输入下的结果。

## 2. Workforce and Inventory：销售冲击与反馈调整

文件：`workforce-inventory.qds`

### 业务背景

企业根据销售、目标库存和库存偏差安排生产，再通过招聘调整劳动力。第 20 个月 `sales` 从 100 增至 150；库存和劳动力不能瞬时调整，因此会出现振荡和逐步收敛。

### 可试验功能

- 完整 Stock/Flow/Connector 模型、STEP 和负反馈环。
- 多 View、Layer、Model 面板和公式依赖分析。
- 多 Run、Run 持久化、Apply Model Parameters from Run、Compare Parameters。
- Live、Interactive、Snapshot、Causes Strip、Causes/Uses Tree、Causal Chain、Loop Analysis、Units Check。
- Sensitivity 和预配置的 Monte Carlo 分布计算。

### 操作与预期

1. Run 后观察 `Inventory` 和 `Workforce`：销售在第 20 个月发生阶跃，库存先下降，随后经生产与招聘反馈恢复。
2. `Default` View 的 **Controls** Layer 包含集中 Parameter Panel；`Analysis` View 保留同一模型的另一份投影。切换 View 不会复制模型定义。
3. 开启 Live，调整 `productivity`、`inventory coverage` 或两个调整时间，观察曲线；建立 Snapshot 后可再次 Run 形成另一组历史结果。
4. 在 Run results 的 Run 列表右键选择一个 Current Run，执行 **Apply Model Parameters from Run**；当前参数按该 Run 更新，不自动开始新 Run。
5. 使用 **Compare Parameters** 并列查看多个 Current Run 的 Model Parameters；不设置基准或计算差值，Outdated/Unknown Run 不列参数值。
6. 开启 **Interactive simulation**，选择标量元素后编辑当前值，使用 Forward/Backward、Hold/Unhold 和 Edit history；终点可保存含编辑日志的 Snapshot。
7. 选中 `Inventory`，使用 **Model → Causes Tree**。默认 Causes Depth=2、Uses Depth=0；增加 Uses Depth 可同时查看上下游。沿箭头应能找到 `productivity → production → Inventory`，并通过 `target workforce → net hire rate → Workforce → production` 解释劳动力调整路径。双击节点定位真实元素，`(cycle)` 表示当前递归分支截断。
8. 在因果图对话框切换 **Fit to Window**、滚轮缩放和平移，再使用 **Copy** 或 **Save PNG**。导出的是完整白底因果场景，不受当前视口缩放/滚动影响，也不是模型 View 或结果曲线图。模型编辑后重新打开对话框以取得新分析快照。
9. 使用 **Model → Causal Chain** 查看 `productivity → Inventory`：应包含 `productivity → production → Inventory` 和经过 `target workforce`、`net hire rate`、`Workforce`、`production` 的第二条路径。使用 **Causes Strip** 对照 `Inventory` 与直接原因的数值历史，区分它与依赖拓扑图的用途。
10. 使用 **Loop Analysis** 和 **Units Check** 检查同一模型的反馈极性与量纲；公式/Sketch 来源保持独立，自动分析不改写手工环标记。
11. 使用 **Sensitivity to all...** 选择一个或多个目标并运行双向扰动。
12. 打开 Monte Carlo 对话框。模型已保存 200 次样本配置：`productivity` 使用 Uniform(0.8, 1.2)，`inventory coverage` 使用带 1–5 截断的 Normal(3, 0.3)。启动后可查看 Summary、Histogram、Box plot 和时间分位数带，或导出 CSV。

## 3. Assertion Checking：业务约束通过与违例

文件：`assertion-checking.qds`

### 业务背景

库存必须保持非负，服务能力还必须满足最低库存约束。模型包含 `nonnegative_inventory` 和 `service_stock_floor` 两个 Conditional Assertions，以及元素 Boundary Check。

### 操作与预期

1. 开启仿真工具栏的 **Assertion Checking**，保持默认参数运行，Run 正常完成。
2. 将 `Demand` 提高到 20，再次运行；库存约束被违反，Run 以断言失败结束。
3. 在 Model Check 面板查看诊断并定位到相应元素或断言。
4. 在 Model 面板的 Assertions 分类编辑条件；在公式编辑器的 Boundary Check 页修改元素边界。

## 4. Lookup Demand：非线性需求、政策阶跃和随机扰动

文件：`lookup-demand.qds`

### 业务背景

基础需求由 `Demand Curve` 给出：默认 Base 表在 TIME=0、5、10 时分别为 0、60、100；另有 High 备选表，使用不同的 X 网格和 Extrapolate 类型，表示更强的需求情景。两组表以稳定 choiceKey 和默认选择保存在同一 QDS 中。`Policy Step` 表示第 5 时刻增加的 20 单位政策需求，`Random Shock` 表示额外随机扰动，`Demand Scale` 是默认值为 1 的数值 Model Parameter，`Total Demand` 是三者之和乘以该比例。

### 操作与预期

1. 在 Model 面板双击 `Demand Curve` 编辑 X/Y 点表，类型为 Continuous。
2. Run 后查看 `Curve Demand`：TIME=2.5 时为 30，TIME=10 时为 100。
3. `Policy Step` 在 TIME=5 时从 0 变为 20。
4. `Random Shock` 使用 `RANDOM UNIFORM(0,20,0)`；模型固定 NOISE SEED=12345，因此重复 Run 可复现。
5. 将默认 Base 表改为 Extrapolate 或 Discrete，比较域外和阶梯行为；保存、撤销或复制元素时 High 表应保持不变。Lookup 本身不单独产生输出序列，应查看调用它的变量。
6. 重开 QDS，确认 Base/High 和默认 Base 均保留。Definition Editor 可通过 Add/Rename/Remove 管理备选表，编辑当前表不会影响其它表。
7. 在 Simulation Settings → Model Parameters 的 Lookup Tables 分组中，把 `Demand Curve` 的 Current choice 改为 High 并 Apply；再次 Run 后 `Curve Demand` 在 TIME=2.5、10 分别为 50、120。切回 Base 可恢复原结果。
8. 画布下方的混合 Parameter Panel 同时包含数值 `Demand Scale` Slider 和 `Demand Curve` ComboBox。开启 Live 后切换 Base/High 或调整比例，图表从 initialTime 重新计算；未选中的 `Demand Curve` 元素也持续显示当前 choice。
9. 分别以 Base/High 创建命名 Run 或 Snapshot，在 **Compare Parameters** 中并列查看 `Demand Scale` 数值和 `Demand Curve` 选择；Run 输入 tooltip 显示 Lookup parameters。对一个 Current Run 执行 **Apply Model Parameters from Run** 可同时恢复数值和 Lookup choice，保存的 `.qdsrun` 重载后仍保留选择记录。
10. 打开 **Monte Carlo...**。模型已保存 200 次样本：`Demand Scale` 为 Fixed=1，`Demand Curve` 为 Weighted Choices，Base/High 权重为 3/1。启动后选择 `Total Demand`，查看分类选择与随机扰动共同形成的 Summary、Histogram 和 Time bands。把 `Demand Curve` 改为 Fixed=High 再运行，可对照固定表与加权抽表；Cases CSV 的 Lookup 列记录每个 Case 实际选择。
11. 在画布选中 `Total Demand`，启动 **Sensitivity to all...** 并确认目标。结果中的 `Demand Curve` 行标明 Base: Base，并显示 High 情景带；它不是虚构的 lower/upper 数值扰动。`Demand Scale` 仍按普通数值参数扰动，全部情景共享同一随机批次种子。

## 5. Demand Distributions：经验需求与补货分布

文件：`demand-distributions.qds`

### 业务背景

配送中心把三类需求合成为每日补货量：历史订单形成 ECDF，合同批次形成离散频数分布，定制订单形成连续分段线性 PDF。三个数值 Model Parameters 分别是 `Base Demand`、`Contract Demand` 和 `Custom Demand`，`Total Replenishment` 为三者之和。模型另用随机公式生成三组样本，便于在同一张图上观察分布形状。

### 操作与预期

1. **Monte Carlo...** 中已保存 200 次样本：`Base Demand` 使用 ECDF + Model Lookup `Observed Demand Table`，`Contract Demand` 使用 Frequency Table + Inline table，`Custom Demand` 使用 Piecewise PDF + Model Lookup `Custom Demand Table`。这三种数学分布与表格来源是两个独立选择。
2. 启动 Monte Carlo 并选择 `Total Replenishment`。历史需求取 1、2、4，累计概率为 0.2、0.5、1；合同批次取 1、2、5，权重为 1、2、1；定制需求在 0–2 上按三角形密度变化。理论均值合计约为 6.3，200 次样本的 Summary 不必恰好等于该值。
3. 在参数编辑对话框中切换 Inline table 与 Model Lookup，可比较持久化表格草稿和模型表引用；普通 Run 不消耗这些 MC 配置，只有 Start Simulation 才执行实验。
4. 六个随机输出分别使用独立 Stream ID 1–6。`Lookup Frequency Sample` 与 `Direct Frequency Sample` 只取 1、2、5；两个 ECDF Sample 只取 1、2、4；两个 PDF Sample 位于 0–2。每对公式分布相同，但使用不同随机流，因此不要求逐点数值相同。
5. 三个 Lookup Sample 使用 6 参数形式，首参引用模型 Lookup；三个 Direct Sample 使用 7 参数形式，前两参引用 `Sample` 维度数组。画布 `Formula Total` Chart 显示三种 Lookup 形式之和；独立 Stream ID 使求值顺序变化不会重新分配随机子序列，重开 QDS 或重复 Run 可复现同一序列。

## 6. External Sales：外部 CSV、缺失数据与派生序列

文件：`external-sales.qds`、`external-sales.csv`

### 业务背景

历史销售记录存放在模型同目录的 CSV 中，TIME=2 的记录缺失。模型用 `GET DIRECT DATA` 读取文件，`Observed Sales` 引用原始 Data；派生 Data `Scaled Sales := Historical Sales * Sales Scale` 按每个 Run 的初始业务比例生成调整序列。

### 操作与预期

1. 保持 QDS 与 CSV 的相对位置，直接打开并 Run。
2. `Observed Sales` 在 TIME=0…4 分别为 100、120、NA、150、170。
3. 默认取数方式为 Raw，因此缺失点保持 NA。将 `Historical Sales` 的 Interpolation 改为 Interpolate 后，TIME=2 会使用相邻点插值 135。
4. 修改 CSV 后重新运行，检查外部输入变化；不要把 CSV 移走，除非同时修改 Data 文件路径。
5. 默认 `Scaled Sales` 与 `Observed Sales` 相同。在 Parameter Panel 或 Simulation Settings 中把 `Sales Scale` 改为 2 并重新 Run，调整序列应为 200、240、NA、300、340；原始 CSV 和既有历史 Run 不被改写。该变化来自新 Run 初始化时重算派生 Data，不是把派生结果存回 Document。

## 7. Supply Chain：生产延迟与出货平滑

文件：`supply-chain.qds`

### 业务背景

订单率在第 5 时刻由 100 升至 150。生产计划跟随订单，但实际生产经 `DELAY1(...,3)` 延迟；出货经 `SMOOTH(...,2)` 平滑。库存由生产与出货之差积分。

### 操作与预期

1. Run 后查看 `Inventory`、`Production`、`Shipments` 和 `Order Rate`。
2. 初始库存为 200，初始生产为 100；订单改变后生产连续渐近到 150，而不是在第 8 时刻瞬时跳变。
3. 切换 Euler/RK4 或改变 DELAY1、SMOOTH 的时间常数，观察库存响应差异。

## 8. Market Allocation：有限供给的地区分配

文件：`market-allocation.qds`

### 业务背景

Boston、Dayton、Fresno 三个地区具有不同需求和优先级。供给随 TIME 增加，模型比较 ALLOC P + MARKETP 与 ALLOCATE BY PRIORITY 两条分配路径。

### 操作与预期

1. Run 应完成全部 12 个月。
2. 最终总需求为 9，供给已经足够，`Total Shipments` 最终为 9。
3. 自动化验收逐时刻比较 `shipments` 与 `direct allocation`，数值容差为 1e-9。
4. 修改地区需求、优先级或供给曲线可调试分配边界。当前数组逐元素结果的 UI 展示能力有限，但数组计算真实执行。

## 9. Financial Investment：投资现金流与回报

文件：`financial-investment.qds`

### 业务背景

项目在第 1 年产生 100 现金流入，第 3 年产生 40 流出，折现率为 10%。模型同时计算 NPV、NPVE，并用每年 120 的回报对照初始 100 投资。

### 操作与预期

1. TIME STEP 和 SAVEPER 均为 1 年，与 IRR 的财期口径一致。
2. Run 后查看 `Net Present Value` 和 `Equivalent NPV` 的时间序列。
3. `Investment Return` 的初始值为 0.2，即 20%。
4. 修改现金流时点、金额或折现率，观察指标变化。

## 10. Asset Depreciation：多财期折旧计划

文件：`asset-depreciation.qds`

### 业务背景

一项投资按五个财期的 0.4、0.15、0.15、0.15、0.15 计划折旧，使用 DEPRECIATE BY SCHEDULE 管理年龄层资产。

### 操作与预期

- Run 后 `Depreciation` 在 TIME=0 和 12 分别为 0.4 和 0.55。
- 可修改 schedule 数组，观察后续财期折旧；自动化验收同时覆盖 QDS 重开后的相同结果。

## 11. Macro Reporting：多产线汇总宏

文件：`macro-reporting.qds`

### 业务背景

三条产线 `LineA/B/C` 的产出分别为 10、20、30。多输出宏 `Summarize` 同时返回总产量、最低和最高产线值。

### 操作与预期

- Run 后 `TotalOutput=60`、`LowestLine=10`、`HighestLine=30`。
- 在 Model 面板的 Macros 分类打开宏，修改 Declaration 或 Equations，再检查调用方输出。

## 12. Array Operations：公司收入排序与排名

文件：`array-operations.qds`

### 业务背景

五家公司收入为 5000、3000、8000、2500、6000。模型计算升序/降序排名并重排原数组，还包含按地区分批的矩阵排序。

### 操作与预期

- 升序收入为 2500、3000、5000、6000、8000；降序为 8000、6000、5000、3000、2500。
- Run 验证 VECTOR SORT ORDER、VECTOR RANK 和 VECTOR REORDER；自动化测试检查完整数组。
- 当前数组逐元素结果的 UI 展示能力有限，不能把首个元素当作整组结果。

## 13. Matrix Analysis：批量逆矩阵

文件：`matrix-analysis.qds`

### 业务背景

模型把不同批次的数据视为转换矩阵，使用 INVERT MATRIX 计算逆矩阵，包含 2×2、批量 2×2 和 3×3 场景。

### 操作与预期

- 首个矩阵为 [[4,7],[2,6]]，逆矩阵按行主序为 0.6、-0.7、-0.2、0.4。
- 可修改矩阵元素观察批量结果；奇异矩阵诊断由既有核心规则处理。

## 14. Market Equilibrium：代数环与求根

文件：`market-equilibrium.qds`

### 业务背景

`Market Price` 用 SIMULTANEOUS 表示相互依赖的市场价格方程；`Sales Capacity` 用 FIND ZERO 搜索使产能残差为零的解。

### 操作与预期

- Run 后 `Market Price=2`，`Sales Capacity=3`，`Capacity Residual=0`。
- 修改 `Target Capacity`，Sales Capacity 应跟随到新的目标值。
- 这两个求解器有明确的合法依赖和参数约束，不应把任意循环公式都当作可求解模型。

## 15. Subscription Service CLD：推荐增长与服务压力

文件：`cld-subscription-service.qds`

### 业务背景

订阅服务的现有客户会带来推荐，推荐形成新客户，构成自我强化的增长过程。同时，客户增多会提高服务负载；响应时间经过一段延迟后上升，客户满意度下降，推荐随之减少。这个纯定性模型用于讨论两种反馈如何共同限制增长，不包含公式、存量、流量或仿真结果。

### 图形与反馈回路

- `Active Customers → Customer Referrals → New Customers → Active Customers` 全为正连接，对应手工标记 **R1 Referral Growth**。
- `Active Customers → Service Load → Response Time → Customer Satisfaction → Customer Referrals → New Customers → Active Customers` 只有 `Response Time → Customer Satisfaction` 为负连接，对应 **B1 Service Pressure**。
- `Service Load → Response Time` 带有 Delay 双线记号。Delay 表示影响需要时间，不改变连接的正极性。
- 两个回路共享 `Customer Referrals → New Customers → Active Customers`，用于观察增长机制和制约机制如何在同一结构中重叠。

### 操作与预期

1. 打开 QDS，辨认六个变量、七条连接上的 `+`/`−`、Delay 以及 R1/B1 环标记。此示例不需要点击 Run。
2. 选择 **Model → Loop Analysis**。由于模型没有公式，**Source** 默认是 **Sketch**；结果应恰好列出一条 Reinforcing 和一条 Balancing 回路，路径与上面一致。
3. 双击 Balancing 结果会高亮该回路的链接；在结果上右键选择 **Select Loop in Canvas**，画布应选中并定位该回路的六个变量及其实际连接。手工 R1/B1 图标只是解释标记，不会生成分析结果。
4. 切换到 **Equations**，结果为空，因为模型没有公式依赖；这不否定 Sketch 中实际存在的两个回路。
5. 在画布右键 `Response Time → Customer Satisfaction`，把极性从 `−` 改为 `+`，再回到 Sketch 分析。原 Balancing 回路现在应显示 Reinforcing，手工 B1 图标不会自动改写。撤销该修改即可恢复保存的示例语义。

## 来源说明

Teacup 由 SDXorg 固定语料中的 Teacup 模型增加加热 Flow、参数角色和分析对象后生成；Workforce–Inventory 使用项目已有的 `tests/data/wfinv.mdl` 业务模型并增加参数面板、Chart、View/Layer 和 Monte Carlo 配置。市场分配、数组排序和矩阵示例由 `tests/data/` 中已有参考模型转换为 QDS。其它模型由项目示例生成器使用正式 Core/IO API 创建。第三方来源与许可约定见 `docs/references/README.md`。

## 开发验收与重新生成

在源码根目录执行，构建目录替换为本机 Release 路径：

```bash
cmake --build <RELEASE_BUILD_DIR> --target example-generator test-io test-app profile-examples --parallel
<RELEASE_BUILD_DIR>/examples/example-generator.exe
<RELEASE_BUILD_DIR>/tests/io/test-io.exe --suite=TestExamples
<RELEASE_BUILD_DIR>/tests/app/test-app.exe --suite=TestExamples
<RELEASE_BUILD_DIR>/tests/profile/profile-examples.exe 20
```

`example-generator` 会显式重新生成除 `assertion-checking.qds` 外的上述 QDS。只有需要重建示例时才运行它；普通测试和 profile 只读取入库文件。直接运行 Qt Test 时遵循项目的 stderr、Qt 平台和字体设置。
