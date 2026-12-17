# 分析数据生命周期重构计划

创建时间：2026-12-16 22:40:56 +08:00

状态：整体目标设计已评审。阶段 A（AnalysisContext 外部数据）已提交为 `00d6fb9`。阶段 B（Run DataInitializer）已实施并完成专项测试、前台 Profile 和最终自审，Release、Debug 全量均为 60/60。Lookup 参数初始选择与 Live 已实施；后续复审明确取消 LookupShock，Interactive 只通过普通数值变量 Set/Hold/Unhold 绕过选定公式，会话内 Lookup 与派生 Data 固定。目标语义见 [分析级外部数据与 Run 级派生 Data 生命周期设计](../design/analysis-data-lifecycle.md)；后续 Lookup 功能衔接见 [Lookup 参数与交互选择顶层设计](../design/lookup-parameters.md)。

## 1. 背景与问题

当前实现把手工、外部和派生 Data 一并放入 DataSnapshot，外部文件通过编译或显式 Reload 刷新长期 Controller 缓存。该结构已经完成值通道重构，但它不能自然表达以下用户语义：

- 每次分析自动取得最新外部数据，分析内多个 Run 共享同一快照；
- Live、Interactive、Sensitivity 和 Monte Carlo 的“一次分析”包含多个 Run；
- 派生 Data 是 Run 初始化时由初始参数生成的数据；Interactive 的数值变量干预只绕过选定公式，会话内 Lookup 和派生 Data 保持固定。

继续围绕现有缓存增加自动 Reload 或按 Case 特判，会让文件读取和派生数据语义被实现绑架，并形成多套生命周期规则。

## 2. 目标与范围

建立三个逻辑边界：

1. Plan 拥有执行结构，可跨分析复用。
2. AnalysisContext 拥有一次分析共享的不可变外部原始数据，启动时读取一次。
3. RunContext/DataInitializer 拥有本 Run 初始输入和派生 Data；普通 Run 与 Interactive 会话均在初始化后保持该数据只读，数值干预不触发重算。

覆盖普通 Run、Live、Interactive、Sensitivity、Experiment/Monte Carlo、取消、销毁、QDS 重开和既有历史结果。迁移完成后删除手动 Reload 的平行语义。

本计划不实现命名备选 Lookup、分类实验、动态 Data、文件监听、新文件格式或完整 Runs 数据归档；这些功能只能使用本计划确认的边界，不能混入迁移提交。LookupShock 已明确取消，不属于本计划或后续 Lookup 功能的待实施范围。

## 3. 方法

1. 先以正式测试固定当前单 Run 数值、NA、数组、GET DATA、派生 DAG、外部 Reader 和生命周期不变量。
2. 用分析边界测试定义文件读取次数，避免把 Plan 编译数或 Run 数当作分析数。
3. 将外部加载从长期 Plan 缓存迁移到分析级共享所有权，所有 Run 类型使用同一启动协议。
4. 将派生 Data 从输入快照准备迁移到 Run DataInitializer；Data-only 结构和实际初始值求值分离，运行期不依赖当前 Document。
5. 每阶段垂直迁移 Core、IO、Controller、Worker/Interactive、测试和 Profile；不得长期保留两套可写外部缓存或两种派生 Data 权威。
6. 每个阶段完成专项测试、可重复 Profile、Release 后 Debug 全量回归和自我审核，然后停止等待用户审核；提交、合并、推送和下一阶段均需明确授权。

## 4. 建议阶段

### 阶段 A：AnalysisContext 外部数据

- 普通 Run 每次启动读取一次。
- Live/Interactive 每次会话读取一次，内部重算、恢复和 Snapshot 不重读。
- Sensitivity/Experiment 每次启动读取一次，所有基准和 Case 共享。
- 加载失败/取消不发布半成品，旧历史结果和已发布请求不变。
- 最终移除 Reload External Data 菜单及长期外部缓存平行路径。

### 阶段 B：Run DataInitializer 与当前派生 Data

- 外部分析数据、手工 Run 数据和派生 Data 的职责分离。
- 派生 Data 在普通非 Literal 初值之前生成完整序列，保留全部 Data 函数和 GET DATA 协议。
- 每个 Run/Case 使用自己的初始 Literal/Lookup 输入；Interactive 会话固定初始 Lookup 和派生 Data，后续普通变量 Set/Hold/Unhold 只进入数值干预日志，不重算或覆盖派生 Data。
- 评估重复 Run 的初始化成本；只有热点证据充分时才增加不可变输入视图共享。

## 5. 验收矩阵

- 分析类型 × Run 数 × 文件变化：验证每分析读取一次、每 Run 零文件 I/O、下一分析使用新内容。
- 正常/空/NA/数组、原始/外部/派生、GET DATA、Euler/RK4、QDS 和 undo/redo。
- Live latest-wins、Interactive Backward/Branch/Replay/Checkpoint、Snapshot 和历史 Run 隔离。
- Sensitivity/MC 多 Case 参数相关派生 Data 使用各自初始输入，外部数据保持一致。
- 加载/初始化失败、取消、reset、Controller/Worker/Session 不同销毁顺序无半成品或悬空引用。
- 不扩大 `.qdsrun`、Compare Parameters 或文件格式能力。

## 6. Profile 与停止规则

固定当前 Release 基线，分别记录：

- 每分析文件读取/解析次数和真实加载时间；
- DataCompiler/DataInitializer 调用次数、派生 self-time、序列分配与共享；
- 普通重复 Run、Live 多 Run、Sensitivity/MC 多 Case 和 Interactive 回放；
- checksum、样本数、诊断和取消不变量。

不把文件 I/O 总耗时归因于 Core，不通过复用旧文件或错误基准派生 Data 获得性能收益。若实施证据要求改变“每分析读取一次”“Interactive 固定 Lookup/派生 Data”或所有权边界，立即停止并先修订设计、重新评审。

## 7. 文档自检记录

- 已区分当前实现与待评审目标，未修改生产代码、测试或 NEWS，未把自动分析加载写成已支持能力。
- 已按普通 Run、Live、Interactive、Sensitivity、MC/Experiment 逐项核对分析边界；多 Run 分析和纯结果查看具有不同文件读取规则。
- 初审补充了分析内结构/来源固定规则：结构或来源修改必须开始新分析，避免 AnalysisContext 内混用不同 Plan。
- 初审曾补充 LookupShock 的实际步边界、RK 阶段一致性和同步选择无顺序语义，并讨论持续型 Shock 重算派生 Data；后续复审已整体取消该方向。最终边界是 Interactive 只绕过选定普通数值变量的公式，Lookup 选择与派生 Data 在会话内固定，不存在 Lookup 专用冲击或数据覆盖。
- Backward 从目标前最近执行 Checkpoint 恢复数值状态并重放普通 Set/Hold/Unhold 日志，没有 Checkpoint 时从初始状态重放。会话初始 LookupValues 不变，重放不产生 Lookup choice 事件或 DataInitializer 专用覆盖；Run Snapshot 不作为执行恢复点。
- 外部原始数据、手工原始数据、派生数据和历史 Run 的所有权及持久化边界分别记录，没有把 AnalysisContext 或 DataInitializer 固化为未评审的类名。
- 新设计、计划及索引中的相对链接已检查有效；最终用户评审重点是当前数据查询语义、Checkpoint/日志恢复、重开会话获得新文件、删除手动 Reload，以及 Interactive 只提供普通数值变量干预、不提供 LookupShock。
- 复审明确 Result Snapshot 的可恢复性边界：外部文件、ODBC 等来源引用不能保证未来返回相同数据，且大数据源不应内嵌到 Snapshot。Snapshot 只保存输出历史和轻量 provenance，保证查看已存结果，不保证重算复现；执行 Checkpoint 的恢复保证仅限仍持有 AnalysisContext 的当前会话。
- 阶段 A 已建立独立 `refactor/analysis-data-lifecycle` 分支。SimulationController 以 New/Existing 准备模式区分新分析和分析内重算：普通 Run、Live/Interactive 开启、Sensitivity 和 Experiment 都加载新外部分析数据；Live 参数重算与 Interactive 步进继续使用当前数据。
- ExternalDataCompileResult 保留文件读取/解析计数，Controller 提供分析数和文件读取数诊断。普通连续 Run、文件失败恢复、Live 文件中途修改、Interactive 步进/重开、Sensitivity/Experiment 共享读取均有正式数值和计数断言。
- Reload External Data 菜单、公开 Controller 入口和翻译已删除；真实 MainWindow 连续两次 Run 自动取得文件新值。既有 Live 结构编辑、初次编译失败后保持会话并恢复的场景均保留。
- 自审新增 Live 外部加载失败恢复场景：旧 Plan 仍存在时，修复文件后的重试必须重新加载而不是使用旧 Run 数据。Controller 以 analysisDataValid 记录准备是否完整成功，失败后的 Existing 重试自动转为新分析加载。
- 阶段 A 以 `3d4d740` 临时 Release worktree 完成 A→B→B→A 前台 Profile。普通积分、Data、外部 Run 和 Live 的 checksum、分配、编译/发布计数保持；analysis_unchanged 为 0/2 派生/复用，analysis_changed 为 1/1，analysis_30_shared_runs 每分析 30 Run 仍只读取/解析一次。墙钟环境波动不作性能归因，结果见 [分析数据生命周期 Profile](../profile/analysis-data-lifecycle.md)。
- Release all-test-targets/all-profile-targets 构建及完整 CTest 60/60 通过；Debug all-test-targets 构建及完整 CTest 60/60 通过。临时 Profile 目录已清理。
- 阶段 A 最终自审确认：每次新分析都实际加载，分析内重算/步进/实验 Case 不重复读取；失败准备使 analysisDataValid 失效，重试不会回退到旧外部数据。Plan、Request/Worker、历史 Run 和 Snapshot 寿命保持，Snapshot 不内嵌外部数据。没有实现 DataInitializer、LookupShock、动态历史 Data、自动监听或 ODBC 新能力。阶段 A 未提交、未合并、未推送，停止等待用户审核。

## 8. 阶段 B 实施记录

- DataCompiler 以内部只读 DataModel 统一 Document 与 Plan ExpandedModel 输入，Definitions 负责 Data-only 结构和原始/外部布局，Evaluate 复用同一 DAG/derive 算法在 Run 初始化生成完整序列；没有复制第二套派生算法。
- 删除 SimulationDataPreparationBaseline、旧派生增量复用状态、准备结果派生/复用计数和 Controller 基线入口。编译/准备 DataSnapshot 的派生槽为空，SimulationExecution 以值语义持有并发布自己的完整 DataSnapshot，DataInitializer 先于普通非 Literal 初值执行。
- Plan 记录是否含派生 Data，无派生模型跳过运行时 DataModel。100 次 raw-only Run 的分配从迁移初版 1300 次/124800 字节恢复为基线 300 次/32800 字节；Evaluate 不建立 Definitions 专用派生 ID 集合。
- 最终自审删除准备上下文中的 DataOptions/Lookup/Literal、Controller 的 Literal 准备缓存及 DataCompilationInput。分析准备只接收外部序列，不再因 Model Parameter 数值变化重建原始快照；每次原始准备由 40 次分配进一步降为 38 次，modelParameterPlanReuse 增加准备数不变的正式断言。
- TestDataCompiler 10/10、TestExternalData 9/9、TestInteractiveSimulation 97/97 通过；新增实验场景证明基准和两个不同 Case 分别得到 `{2,4}`、`{2,4}`、`{4,8}`，不会复用基准派生 Data。Controller 外部数据三项、Live Lookup/Data 刷新和 MainWindow 自动加载入口均通过。
- 以 `00d6fb9` 临时 Release worktree 完成 Data、普通积分、外部数据和 Live/Interactive 的 A→B→C→D 前台 Profile。raw_prepare 不再计算派生节点；derived_data_run checksum 为 256，每 Run 初始化成本与分配已单列；raw-only 分配、外部读取次数、Live 编译数、Interactive 回放 checksum/分配保持。结果见 [分析数据生命周期 Profile](../profile/analysis-data-lifecycle.md)。
- 最终代码重新构建 Release all-test-targets/all-profile-targets 和 Debug all-test-targets。Debug CTest 60/60 通过。Release 最初两轮均为 58/60，仅 editor-commands 与 editor-sensitivity-dialog 因 `OpenClipboard`/`Unable to obtain clipboard` 失败；剪贴板环境恢复后，TestEditor 三个场景与 TestSensitivityDialog 场景顺序复测通过，最终 Release CTest 60/60 通过。未修改测试或关闭用户程序规避。
- 临时 Profile worktree 与构建目录已清理。阶段 B 未合并或推送，未实现 Lookup 参数、LookupShock、跨 Run 派生缓存或动态历史 Data。
