# 主要功能示例设计

状态：14 个正式示例、说明、生成器、专项测试和 Profile 已完成；派生 Data、Lookup 分类实验、三种表格型 MC 分布及六种表格随机公式形式均有实际可运行示例。Release、Debug 全量 CTest 均为 60/60，当前在独立分支等待审核，尚未提交、合并或推送。

## 1. 目的与范围

所有主要功能都应有用户可以直接打开、操作和观察的示例。示例同时服务于功能试验、使用方式说明和开发调试，不能只依赖单元测试夹具、第三方语料或临时模型。

每个示例至少包含：

- 明确的模型业务背景：描述什么实际系统、变量代表什么、用户要观察什么问题；
- 实际可用的原生 `.qds` 文件；
- 与该功能直接相关的操作入口和预期可观察结果，使用户能够确认示例确实演示了目标功能，而不是只有同名元素。

示例以 `examples/` 为唯一正式模型目录。一个业务模型可以覆盖多个相互关联的主要功能，不机械地为每个功能复制一份模型；但不得因模型只具备通用 Stock/Flow 就声称覆盖 Live、Interactive、Monte Carlo、分析工具或其它专项能力。

## 2. 与测试和 profile 的边界

- 示例不替代正常路径、边界、错误、undo/redo、持久化等自动化测试，也不替代可重复 profile。
- 测试夹具追求最小和精确，示例追求业务语义清楚、操作路径完整；两者可以共享模型来源，但不能互相冒充。
- 第三方模型可用于兼容性回归，不自动成为本项目主要功能示例；正式示例必须确认本程序能够打开并执行目标场景。
- 示例模型、业务背景和操作说明必须同步入库，不使用只存在于本机或临时目录的文件完成验收。

## 3. 验收要求

- 通过正式 QDS 读取路径打开，文件完整且没有依赖本机绝对路径或临时资源。
- 按说明能够实际执行目标功能，并观察到文档所述结果；不能只验证 ZIP/XML 可解析。
- 示例中的参数、初始值、仿真设置和相关配置足以复现场景。需要外部数据时，资源与相对路径规则必须一并明确。
- 对调试有价值的正常与异常表现应如实说明，不为了展示成功而删去功能的关键边界。

## 4. 本轮覆盖清单

主要功能按用户任务族组织，不为同一算法的每个函数变体机械复制模型。业务背景、操作步骤和预期结果统一写入 `examples/README.md`。

| QDS | 业务背景 | 主要覆盖 |
| --- | --- | --- |
| `teacup.qds` | 茶汤在室温下冷却，并可由恒温加热器补偿热量损失 | 三类 Model Parameters、元素/面板 Slider、Canvas Chart、Euler/RK4、Live、Snapshot、单位 |
| `workforce-inventory.qds` | 销售阶跃后，企业通过招聘和库存调整恢复交付能力 | 完整 SFD、STEP、Connector/反馈环、多 View/Layer、Run 管理与持久化、Apply Model Parameters、Compare Parameters、Interactive、Causes/Uses 因果分析图与 PNG 导出、Causal Chain、Causes Strip、Loop/Units、Sensitivity、预配置 Monte Carlo |
| `assertion-checking.qds` | 库存与服务能力的业务约束 | Boundary/Conditional Assertions、开关、通过与违例诊断；沿用现有模型 |
| `lookup-demand.qds` | 需求随时间按非线性曲线变化，并叠加政策阶跃和随机扰动 | Base/High 命名备选表、Lookup Model Parameter/Current choice、数值/Lookup 混合 Parameter Panel、Live ComboBox、Run 选择持久化/tooltip/Apply/Compare Parameters、Monte Carlo Fixed/Weighted Choices、Sensitivity 分类情景、Continuous/Extrapolate、STEP、固定随机种子、图表 |
| `external-sales.qds` + `external-sales.csv` | 导入带缺失记录的历史销售序列，并按业务比例形成调整序列 | Data、GET DIRECT DATA、相对路径、插值、NA、派生 Data 按 Run 初始参数重算及结果展示 |
| `demand-distributions.qds` | 配送中心把历史需求、合同批次和定制需求合成补货量，并比较经验分布的不同抽样表达 | Monte Carlo Frequency Table/ECDF/Piecewise PDF、InlineTable/ModelLookup、RANDOM FREQUENCY/ECDF/PIECEWISE PDF 的 Lookup 与直接数组形式、独立 Stream ID、统计结果与图表 |
| `supply-chain.qds` | 订单阶跃后，生产延迟和出货平滑影响库存 | Stock/Flow、DELAY1、SMOOTH、动态反馈与积分 |
| `market-allocation.qds` | 多地区需求在有限供给下按优先级分配 | 数组、ALLOC P、MARKETP、ALLOCATE BY PRIORITY、总量守恒 |
| `financial-investment.qds` | 项目投资、阶段现金流和折现评价 | NPV、NPVE、INTERNAL RATE OF RETURN、时间输入 |
| `asset-depreciation.qds` | 多财期资产按计划计提折旧 | 数组、DEPRECIATE BY SCHEDULE、财期递推 |
| `macro-reporting.qds` | 汇总多条产线的总产量与产能上下界 | 多输出宏、MIN/MAX、宏输出绑定 |
| `array-operations.qds` | 多家公司收入排序、排名与重排 | 数组、VECTOR SORT ORDER/RANK/REORDER |
| `matrix-analysis.qds` | 多批次转换矩阵的逆矩阵分析 | 多维数组、INVERT MATRIX、批量矩阵 |
| `market-equilibrium.qds` | 市场出清价格与产能目标的代数求解 | SIMULTANEOUS、FIND ZERO、残差与收敛结果 |

## 5. 制作与验收工具

- `example-generator` 是显式运行的可重复生成工具，使用 Core/IO 正式 API 创建或导入模型并保存 QDS；测试和 profile 不调用它，不改写源码目录。
- `test-io --suite=TestExamples` 逐个打开全部示例，检查专项语义并执行实际仿真；外部 Sales 使用 `compileSimulationWithExternalData` 和示例目录，验证相对资源及 Sales Scale 改变后的派生序列。Lookup Demand 验证保存的 Weighted Choices；Demand Distributions 验证三种 MC 分布及表格来源、两种随机公式形式的支撑值和独立 Stream ID 复现。另以临时目录执行 QDS 保存/重开验收。
- `profile-examples` 对全部示例重复执行打开、编译和 Run，逐模型输出样本数、checksum、状态及分阶段耗时/计数，用于发现异常解析、编译和结果复制；不设置脱离示例验收需要的性能阈值。固定结果见 [示例 Profile](../profile/examples.md)。
- 主综合示例还需在真实 MainWindow 中验收 Chart、Slider 面板、View/Layer 和 Model 面板可见语义，不能只凭 Core 编译推断 UI 可用。Workforce–Inventory 另按说明实际打开 Causes/Uses 图、调整深度、导出 PNG 并查看 Causes Strip，核对文档中的真实路径与预期图象；这些场景已由功能专项测试保护，文档验收复用其正式入口，不新增平行分析算法。Lookup Demand 与 Demand Distributions 还需打开真实 Monte Carlo 对话框，确认保存的样本数和参数配置已进入正式 UI；Lookup 分类 Sensitivity 通过现有正式执行路径验证情景结果。

实施时不借补示例顺带修改生产功能；发现功能 bug 时先记录并报告根因，由用户决定是否另立修复工作。完成后执行适用的自动化验证和全量回归，停止等待审核，不自动提交、合并或推送。
