# 分析级外部数据与 Run 级派生 Data 生命周期设计

状态：目标设计已评审；阶段 A（分析级外部数据）已提交为 `00d6fb9`，阶段 B（Run DataInitializer）已实施并完成专项测试、Profile 和最终自审，Release、Debug 全量均为 60/60。当前编译/准备快照只包含原始与外部 Data；每个 Run 在普通初值之前生成自己的完整派生 Data。Lookup Model Parameter 的初始 Current choice 与 Live 选择控件已实施；持续型 LookupShock 和分类实验仍未实施。参数化 Lookup 的衔接见 [Lookup 参数与交互选择设计](lookup-parameters.md)，实施边界见 [分析数据生命周期重构计划](../history/2026-12-16-analysis-data-lifecycle.md)。

## 1. 目标与核心判断

本设计解决两个相互独立但需要统一生命周期的问题：

1. 外部文件应在每次分析开始时自动读取，而不是依赖用户手动 Reload，也不能在分析内每个 Run 重复读取。
2. 外部原始 Data 在分析内固定；派生 Data 按当前情景计算。持续型 Interactive Shock 可以重新计算并替换当前派生 Data，但不重写已经产生的仿真历史和状态。

核心原则：

- Plan 只描述执行结构，可跨分析复用。
- 一次分析只建立一份外部原始数据快照，分析内所有 Run 共享。
- 每个 Run 固定自己的手工原始 Data 和 Literal/Lookup 初始输入，并计算初始派生 Data。
- 当前派生 Data 在两次持续型冲击之间只读；冲击后可以用新计算结果替换，GET DATA 只查询当前数据，不要求建立版本实体、版本 ID 或长期版本缓存。
- 所有运行期 Data 读取和 GET DATA 查询零文件 I/O。
- 功能语义不由当前 DataSnapshot、Controller 缓存或显式 Reload 的实现方式决定。

## 2. “一次分析”的用户语义

| 用户操作 | 分析边界 | 外部文件读取 |
| --- | --- | --- |
| 普通命名 Run | 每次显式启动 Run 是一次分析 | 启动时一次 |
| Live simulation | 从开启到关闭是一次分析 | 开启时一次；所有参数触发的完整重算共享 |
| Interactive simulation | 从开启到关闭是一次分析 | 开启时一次；步进、回退、分支和 Snapshot 共享 |
| Sensitivity | 每次显式启动分析，包括基准及全部扰动 Run | 启动时一次 |
| Monte Carlo / 参数实验 | 每次显式启动实验，包括全部 Case | 启动时一次 |
| 图表、表格、目标切换、Compare | 只查看已有结果，不建立执行分析 | 不读取 |
| 失败后用户再次启动 | 是新分析 | 重新读取 |

“一次分析”不是一次 Run、一次对话框打开或一次 Plan 编译。分析开始后，其结构、外部来源公式和路径基准固定；需要修改这些定义时，应结束当前分析并启动新分析，不能在同一 AnalysisContext 中换用另一套结构。若编辑已经使缓存 Plan 失效，下一次准备必须按新分析重新加载，不能仅替换 Plan 后继续使用旧外部分析快照。纯运行输入值变化可以按下列规则在分析内建立新 Run。

- Live 中 Slider/Lookup 参数变化产生的新 Run 仍属于当前分析。
- Interactive 的 Backward、Branch、Replay 和 Snapshot 不产生新分析。
- MC 的 10000 个 Case 共享同一外部数据快照，不读取 10000 次。
- 实验结果查看、CSV 导出和目标切换不改变数据快照。

文件在分析期间发生变化时，当前分析继续使用启动时的快照。用户通过再次 Run、重新启动实验或重开 Live/Interactive 获得新文件内容；不使用文件监听、mtime/size 猜测或隐式中途换档。

## 3. 逻辑对象与唯一权威

以下名称首先表示逻辑职责，不要求机械创建同名类：

```text
Document
    当前模型定义、手工原始 Data、Lookup/Literal 默认值
        ↓
SimulationPlan
    执行 AST、Data-only 结构、布局与调度；不含实际数据内容
        ↓
AnalysisContext
    本次分析的不可变定义视图、外部原始数据快照、来源与诊断
        ↓
RunContext
    本 Run 初始 Literal/Lookup 输入
    本 Run 手工原始 Data 视图
    本 Run 当前派生 Data
        ↓
Runtime Interventions
    Interactive 后续 Set/Hold/LookupShock 等运行时事件
    持续型选择 Shock 可重新计算并替换当前派生 Data
```

| 对象 | 唯一职责 | 生命周期 |
| --- | --- | --- |
| Plan | 执行结构和固定槽位 | 可跨分析、跨 Run 复用 |
| AnalysisContext | 一次分析共享的外部原始数据和不可变来源事实 | 覆盖该分析全部 Run/Worker |
| RunContext | 一次 Run 的初始输入和当前派生 Data | 覆盖该 Run 及其交互恢复状态 |
| Runtime Interventions | 当前 Interactive 分支的运行时变化及持续型派生 Data 重算/覆盖 | 只影响应用事件后的运行时求值和当前查询，不改写更早历史 |
| SimulationRun | 已产生的不可变历史结果 | 不被后续分析或文件变化修改 |

不允许出现两套可写外部数据权威。AnalysisContext 的外部序列由 Reader 一次性发布后只读，Document 不保存加载结果，Worker 不反向读取当前 Document。

## 4. 外部数据的分析级加载

### 4.1 启动协议

每次分析开始时：

1. 固定本次分析的来源公式、路径基准和 DataLayout。
2. 使用现有 ExternalDataLoadContext、Reader、取消和诊断协议加载全部外部来源。
3. 同次加载按规范化来源去重；相同文件的不同选择器继续共享读取/解析结果。
4. 全部加载和原始布局校验成功后，一次性发布不可变外部数据快照。
5. 分析内每个 Run 只读共享该快照；运行期不访问文件。

新分析即使沿用相同 Plan、相同路径和相同文件，也重新读取。不得为了省去文件 I/O 而复用上一分析的外部快照。

### 4.2 失败、取消与所有权

- 文件打开、读取、编码、解析、映射、时间轴或原始布局失败时，不启动该分析的后续 Run，不发布半成品快照。
- 取消是独立终止状态，不转换成空数据、NA 或普通格式错误。
- 新分析失败不修改已有历史 Run，也不破坏仍在显示的旧分析结果。
- 异步实验 Request、Live Worker 和 Interactive Session 通过共享所有权保证外部分析快照寿命；Controller 销毁或后续新分析不能使已发布请求悬空。
- Save As 只影响下一次分析的路径基准，不改写当前分析的来源字符串或已加载内容。

### 4.3 显式 Reload 的迁移边界

阶段 A 已完成手动入口迁移：

- 普通 Run 和各类分析自动获得新文件内容，不再需要手动 Reload。
- Live/Interactive 通过重开会话开始新分析；结构失效后的下一次完整准备也按新分析加载。
- Reload External Data 菜单和公开 Controller 入口已删除，不保留自动分析与手动 Reload 两套并行语义。
- Controller 只保存当前/下一执行所需外部分析数据；每次新分析都重新加载，不因旧缓存存在而跳过。

## 5. Run 级当前派生 Data

### 5.1 Data 初始化不是普通 INITIAL 求值

派生 Data 生成完整时间序列，不是在 initialTime 求一个标量。执行顺序：

```text
分析级外部原始数据 + 本 Run 手工原始 Data + 本 Run 初始 Literal/Lookup
        ↓
DataInitializer
    校验原始布局
    按 Data-only DAG 求值完整派生 DataSeries
    建立本 Run 的当前派生 Data
        ↓
普通 Stock/Variable 非 Literal 初值
        ↓
Euler/RK4 或 Interactive 步进
```

DataInitializer 继续使用既有样本时间并集、NA、X IF MISSING、TIME SHIFT、CUMULATE/CUMULATEF、数组和布局协议。它可以在 Run 初始化阶段执行，但不能降级成普通逐点 INITIAL 公式。

### 5.2 单一事实与共享

- Document 只保存派生方程，不保存派生结果。
- 原始外部 Data 属于 AnalysisContext；手工原始 Data 在建立 RunContext 时固定。
- 派生 Data 是 Run 执行上下文私有的当前计算结果，不是 Document 中第二份可写输入。普通 Run 在初始化后保持不变；Interactive 的持续型 Shock 可以直接覆盖 Session 私有的当前派生 Data。
- 历史 SimulationRun 不因这一设计自动保存完整派生 DataSeries；是否作为输出历史保存继续由既有输出协议决定。覆盖当前派生 Data 不得修改已经产生的输出历史。
- 相同输入的多个 Run 在逻辑上拥有等价计算结果。首版不得为共享而建立长期平行权威；只有 Profile 证明重复初始化是热点后，才可评审共享不可变计算结果。

### 5.3 参数与 Lookup

每个普通 Run、Live 重算和实验 Case 都是独立 Run：

- 使用该 Run 的初始 Literal/Lookup 输入生成派生 Data。
- Live 改变参数后建立新 Run，因此整个派生 Data 按新参数重新生成。
- Sensitivity/MC 的每个 Case 使用自己的初始参数；外部原始数据仍是分析级共享快照。
- 不能复用基准 Case 的派生 Data，同时又让普通公式使用扰动后的 Lookup/Literal。

### 5.4 当前实现边界

- DataCompiler 使用同一套 Data-only DAG、诊断和 derive 算法提供 Definitions 与 Evaluate 两种模式。Definitions 在 Plan 编译和分析快照准备时校验结构及原始/外部布局，派生槽保持为空；Evaluate 只在 Run 初始化时生成完整序列。分析快照准备不接收 DataOptions/Lookup/Literal，取数方式和运行值只由 Request 与 DataInitializer 使用。
- Run 初始化视图只读引用 Plan 的 ExpandedModel、当前 Request 的原始/外部 DataSnapshot、DataOptions、LookupValues 和 LiteralValues。初始化成功后按既有 DataLayout 发布该次执行私有快照，普通求值和 GET DATA 仍按固定下标读取。
- 初始化诊断产生 Failed Run，不发布半成品快照；已经发布的历史 Run、Request 和外部分析数据不变。
- Plan 记录是否存在派生 Data。没有派生节点时直接使用原始/外部分析快照，不建立运行时 DataModel，也不增加 Run 初始化分配。
- 当前普通 Run 和既有 Interactive 路径都在每次初始化时建立自己的派生数据。持续型 Shock 的覆盖与 Checkpoint 日志重算仍属于后续 Lookup 参数功能，不在阶段 B 提前实现。

## 6. Interactive 冲击与当前派生 Data

外部原始 Data 在分析内固定；派生 Data 由 Interactive Session 私有持有。持续型 LookupShock 生效时，使用同一外部分析数据和新的当前选择重新计算完整派生 Data，并直接覆盖当前结果，不保留旧副本或建立版本管理。

若会话初始选择 Base，第 20 步切换 Lookup 到 High：

- 普通运行时 Lookup 调用从事件生效位置起使用 High。
- 派生 Data 按 High 重新计算并覆盖当前结果；CUMULATE、TIME SHIFT 等完整序列运算都在这次重算中按同一当前选择执行。
- 第 20 步后的 GET DATA 查询当前派生 Data，因此查询时间 5 或时间 25 都读取 High 下的结果；它查询的不是“过去仿真实际使用的 Data 历史”。
- 已经产生的 Stock 状态、输出样本、状态函数历史和其它执行事实不被覆盖；只有 Session 当前派生 Data 和事件后的运行时求值使用新结果。
- 重算或直接覆盖失败时不得破坏最后一个有效执行状态，旧当前派生 Data 保持到新结果完整可用之后才能被替换。

Backward 不依赖旧派生 Data 副本：

1. 选择目标点之前最近的执行 Checkpoint；没有可用点时从初始状态开始。这里的 Checkpoint 不是保存结果的 Run Snapshot。
2. 恢复该点执行状态和当时输入选择，并按这些输入重新计算当前派生 Data；Checkpoint 不需要保存旧派生 Data 副本。
3. 重放目标点之前的日志；每次遇到持续型 LookupShock，都按同一 DataInitializer 重新计算并直接覆盖当前派生 Data。
4. 成功后替换当前分支，目标之后的历史、日志和缓存继续按既有规则截断。

恢复和重放不重新读取外部文件。现有单步 SetValue/Hold 是否构成持续型参数 Shock 由各自事件语义决定，不能仅因会修改当前值就自动触发派生 Data 重算。

若未来需要“GET DATA 的过去查询固定返回当时旧选择结果”，则它属于另一套带历史查询语义的数据机制；当前设计明确查询当前派生 Data，不保存这种历史副本。

## 7. 诊断、持久化与范围边界

- Data-only 结构错误、环和非法引用继续在结构编译阶段诊断。
- 外部来源加载错误在分析启动阶段诊断。
- 依赖实际初始值的派生求值错误在该 Run 的 DataInitializer 中诊断；普通 Run、Live 和实验 Case 的终止/部分失败政策沿用各自既有协议，不在本重构中顺带统一。
- QDS 继续保存模型定义、手工原始数据和外部来源公式，不保存外部分析快照或派生结果作为第二权威。
- Result Snapshot 与 `.qdsrun` 只保证准确保存和重新查看已经输出的结果，不保证恢复执行过程或重新计算得到同一分析。它们不内嵌外部原始 Data、文件内容、ODBC 结果集或完整派生 DataSeries；外部数据源可能很大，而且文件、数据库、权限和查询结果都可能变化。Data 变量已经输出的历史样本可以随结果保存，但不等于外部数据源归档。
- 来源公式、路径或查询等轻量元数据如被保存，只用于 provenance，不构成可恢复性承诺，也不得保存 ODBC 凭据。若未来需要跨会话 100% 可复现归档，必须由用户显式选择并单独设计数据固化、不可变数据集身份或外部版本协议，不能由普通 Snapshot 隐式承担。
- 执行 Checkpoint 的恢复保证仅限 AnalysisContext 和外部分析数据仍由原 Session 持有的当前会话；Checkpoint 不进入 Result Snapshot，也不提供跨会话外部数据保证。
- 不实现文件自动监听、按时间分段并保存历史查询副本的动态 Data、Excel/VDF 新能力或外部数据不确定性的逐 Case 随机抽样。若需要外部数据集本身的不确定性，应使用显式多数据情景设计，而不是每个 Case 重读同一文件。

## 8. 迁移与验收边界

实施必须分阶段并分别评审：

1. 建立 AnalysisContext 外加快载，覆盖普通 Run、Live、Interactive、Sensitivity 和 Experiment，最后删除手动 Reload 平行语义。
2. 将派生 Data 迁移到 Run DataInitializer，原始/外部分析数据与 Run 当前派生 Data 分离。
3. 在后续 Lookup 参数功能中使用上述边界，不在迁移过程中同时实现命名备选表 UI 或新实验类型。

每个阶段必须覆盖：

- 普通连续两次 Run 文件变化：各读取一次并分别使用当时内容。
- Live 多次参数重算、Interactive 回退/回放、Sensitivity 多扰动、MC 多 Case：整个分析只读取一次，所有 Run 结果一致可复现。
- 文件在分析中途改变：当前分析不变，下一分析更新。
- 加载失败、取消、Worker/Session 销毁和新旧分析交替：无半成品、悬空指针或旧结果污染。
- 手工/外部/派生 Data、数组/NA、GET DATA、Euler/RK4、QDS 重开、undo/redo 和既有黄金结果。
- 参数相关派生 Data 在不同 Run/Case 中使用正确初始输入；Interactive LookupShock 重算并覆盖当前派生 Data，GET DATA 查询当前结果，历史输出不变，Checkpoint/日志回放可重建同一过程。
- Profile 分别记录每次分析读取/解析次数、DataInitializer 次数和 self-time、派生序列分配、普通重复 Run、多 Case 和 Live；与当前实现同场景比较 checksum、分配和缓存共享成本，不以文件 I/O 总耗时代替 Core 性能结论。
