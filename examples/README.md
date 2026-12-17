# ZhiChangSim 示例模型

这些模型用于实际试验主要功能和辅助调试。通过 **File → Open** 打开对应 `.qds`，再使用 **Simulation → Run**。Run 默认自动保存到模型伴生目录；可用 **Simulation → Manage Runs...** 管理、卸载或重新载入。

每个示例都可以直接运行。涉及交互的操作会先说明入口和预期现象；数组示例的逐元素结果查看仍受当前数组结果 UI 限制，但模型会真实编译和执行，自动化验收检查其完整数组结果。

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
7. 使用 Model 菜单中的因果树、使用树、因果链、Loop Analysis 和 Units Check 分析同一模型。
8. 使用 **Sensitivity to all...** 选择一个或多个目标并运行双向扰动。
9. 打开 Monte Carlo 对话框。模型已保存 200 次样本配置：`productivity` 使用 Uniform(0.8, 1.2)，`inventory coverage` 使用带 1–5 截断的 Normal(3, 0.3)。启动后可查看 Summary、Histogram、Box plot 和时间分位数带，或导出 CSV。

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

## 5. External Sales：外部 CSV 与缺失数据

文件：`external-sales.qds`、`external-sales.csv`

### 业务背景

历史销售记录存放在模型同目录的 CSV 中，TIME=2 的记录缺失。模型用 `GET DIRECT DATA` 读取文件，`Observed Sales` 引用该 Data。

### 操作与预期

1. 保持 QDS 与 CSV 的相对位置，直接打开并 Run。
2. `Observed Sales` 在 TIME=0…4 分别为 100、120、NA、150、170。
3. 默认取数方式为 Raw，因此缺失点保持 NA。将 `Historical Sales` 的 Interpolation 改为 Interpolate 后，TIME=2 会使用相邻点插值 135。
4. 修改 CSV 后重新运行，检查外部输入变化；不要把 CSV 移走，除非同时修改 Data 文件路径。

## 6. Supply Chain：生产延迟与出货平滑

文件：`supply-chain.qds`

### 业务背景

订单率在第 5 时刻由 100 升至 150。生产计划跟随订单，但实际生产经 `DELAY1(...,3)` 延迟；出货经 `SMOOTH(...,2)` 平滑。库存由生产与出货之差积分。

### 操作与预期

1. Run 后查看 `Inventory`、`Production`、`Shipments` 和 `Order Rate`。
2. 初始库存为 200，初始生产为 100；订单改变后生产连续渐近到 150，而不是在第 8 时刻瞬时跳变。
3. 切换 Euler/RK4 或改变 DELAY1、SMOOTH 的时间常数，观察库存响应差异。

## 7. Market Allocation：有限供给的地区分配

文件：`market-allocation.qds`

### 业务背景

Boston、Dayton、Fresno 三个地区具有不同需求和优先级。供给随 TIME 增加，模型比较 ALLOC P + MARKETP 与 ALLOCATE BY PRIORITY 两条分配路径。

### 操作与预期

1. Run 应完成全部 12 个月。
2. 最终总需求为 9，供给已经足够，`Total Shipments` 最终为 9。
3. 自动化验收逐时刻比较 `shipments` 与 `direct allocation`，数值容差为 1e-9。
4. 修改地区需求、优先级或供给曲线可调试分配边界。当前数组逐元素结果的 UI 展示能力有限，但数组计算真实执行。

## 8. Financial Investment：投资现金流与回报

文件：`financial-investment.qds`

### 业务背景

项目在第 1 年产生 100 现金流入，第 3 年产生 40 流出，折现率为 10%。模型同时计算 NPV、NPVE，并用每年 120 的回报对照初始 100 投资。

### 操作与预期

1. TIME STEP 和 SAVEPER 均为 1 年，与 IRR 的财期口径一致。
2. Run 后查看 `Net Present Value` 和 `Equivalent NPV` 的时间序列。
3. `Investment Return` 的初始值为 0.2，即 20%。
4. 修改现金流时点、金额或折现率，观察指标变化。

## 9. Asset Depreciation：多财期折旧计划

文件：`asset-depreciation.qds`

### 业务背景

一项投资按五个财期的 0.4、0.15、0.15、0.15、0.15 计划折旧，使用 DEPRECIATE BY SCHEDULE 管理年龄层资产。

### 操作与预期

- Run 后 `Depreciation` 在 TIME=0 和 12 分别为 0.4 和 0.55。
- 可修改 schedule 数组，观察后续财期折旧；自动化验收同时覆盖 QDS 重开后的相同结果。

## 10. Macro Reporting：多产线汇总宏

文件：`macro-reporting.qds`

### 业务背景

三条产线 `LineA/B/C` 的产出分别为 10、20、30。多输出宏 `Summarize` 同时返回总产量、最低和最高产线值。

### 操作与预期

- Run 后 `TotalOutput=60`、`LowestLine=10`、`HighestLine=30`。
- 在 Model 面板的 Macros 分类打开宏，修改 Declaration 或 Equations，再检查调用方输出。

## 11. Array Operations：公司收入排序与排名

文件：`array-operations.qds`

### 业务背景

五家公司收入为 5000、3000、8000、2500、6000。模型计算升序/降序排名并重排原数组，还包含按地区分批的矩阵排序。

### 操作与预期

- 升序收入为 2500、3000、5000、6000、8000；降序为 8000、6000、5000、3000、2500。
- Run 验证 VECTOR SORT ORDER、VECTOR RANK 和 VECTOR REORDER；自动化测试检查完整数组。
- 当前数组逐元素结果的 UI 展示能力有限，不能把首个元素当作整组结果。

## 12. Matrix Analysis：批量逆矩阵

文件：`matrix-analysis.qds`

### 业务背景

模型把不同批次的数据视为转换矩阵，使用 INVERT MATRIX 计算逆矩阵，包含 2×2、批量 2×2 和 3×3 场景。

### 操作与预期

- 首个矩阵为 [[4,7],[2,6]]，逆矩阵按行主序为 0.6、-0.7、-0.2、0.4。
- 可修改矩阵元素观察批量结果；奇异矩阵诊断由既有核心规则处理。

## 13. Market Equilibrium：代数环与求根

文件：`market-equilibrium.qds`

### 业务背景

`Market Price` 用 SIMULTANEOUS 表示相互依赖的市场价格方程；`Sales Capacity` 用 FIND ZERO 搜索使产能残差为零的解。

### 操作与预期

- Run 后 `Market Price=2`，`Sales Capacity=3`，`Capacity Residual=0`。
- 修改 `Target Capacity`，Sales Capacity 应跟随到新的目标值。
- 这两个求解器有明确的合法依赖和参数约束，不应把任意循环公式都当作可求解模型。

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
