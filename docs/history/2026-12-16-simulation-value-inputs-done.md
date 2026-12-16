# 仿真执行结构与运行值重构计划

创建时间：2026-12-16 09:49:07 +08:00

状态：顶层计划已评审；阶段 0 已提交为 `eda744d Unify simulation plan invalidation`，阶段 1 已提交为 `3522d13 Separate simulation data snapshots from plans`，阶段 2 已提交为 `be4c149 Move lookup values into simulation requests`。阶段 3 已提交为 `8825dc3 Move data values and options into simulation requests`，阶段 4 已提交为 `68e7506 Add explicit external data reloads`。阶段 5 整体收口已完成，全部专项测试、Profile、自我审核和 Release/Debug 各 60/60 全量门禁通过；用户已最终审核并明确授权阶段 5 提交、合并到 master 和推送，计划完成。目标语义见 [仿真执行结构、运行值与数据快照顶层设计](../design/simulation-value-inputs.md)。

## 1. 背景与目标

当前执行结构、Lookup/Data 内容、外部加载结果和派生序列共同固定在 Plan 中；普通元素、Macro、Assertion、SimulationSettings 又通过不同路径推进 planRevision。缓存重建入口虽已集中，但“什么使 Plan 失效”和“数据内容属于谁”尚无统一权威。

本重构先统一执行准备和失效边界，再迁移运行值。目标是让 Plan 只对应执行结构，DataSnapshot 统一承载实际数据，Request 固定本次输入；不借机扩张 UI、实验类型或 Run 比较功能。

## 2. 总体方法

1. 以 Core 的编译使用语义为权威，统一 Plan 结构分类；App 维护 revision，但不再由分散编辑入口各自推断依赖。
2. 用显式 SimulationPlanCacheKey 管理缓存，所有 Run 类型共用一个准备和重建判定。
3. 用 DataSnapshot 统一手工、外部和派生数据的执行接口，同时保留各自取得来源的职责。
4. Plan 的 DataLayout 约束所有快照；形状变化只能来自 Document 结构编辑。
5. 每阶段垂直迁移 Core、Controller、Worker、必要 I/O、测试和 profile，并停止等待评审；最终删除旧固定值路径，不保留长期平行模型。

## 3. 阶段划分

### 阶段 0：统一 SimulationPlanCacheKey 与结构失效政策

- 盘点公式、名称、单位、维度、Macro、Assertion、SimulationSettings、Noise Seed、Lookup/Data 和编译选项的真实依赖。
- 建立单一 Plan 缓存键与重建判定，覆盖无缓存、reset、编译失败和全部 Run 类型。
- 普通 ChangeSet 与专用定义命令使用同一结构影响政策；审计并保留遗漏场景的正式回归。
- 本阶段原则上保持现有重建语义，只统一权威和诊断基线；任何行为修正单独列出并验收。

### 阶段 1：建立统一 DataSnapshot 与 DataLayout 契约

- 将手工原始、外部加载和派生 Data 的执行读取统一到不可变快照及固定槽位。
- 统一核心形状校验；Document 继续拥有形状，Loader 只负责映射，Runner 不处理来源差异。
- 保持现有数据数值、NA、GET DATA、Euler/RK4 和外部 Reader 协议；本阶段可先保持现有编辑重编语义。
- 运行期继续零文件 I/O，已发布请求与后续 Document/文件变化隔离。

### 阶段 2：Lookup 值与选项通道

- 独立/内联 Lookup、Lookup 运算和引用 Lookup 的状态函数改用 Request 固定值。
- 纯表值和 Lookup 类型变化复用 Plan，Runner 初始化直接绑定。
- 派生 Data 使用同一 Request 中的 Lookup 值准备，不保留 Plan 内第二份表值权威。
- 不增加命名备选表或新 UI。

### 阶段 3：手工原始 Data 与取数选项通道

- 手工原始 DataSeries 进入 DataSnapshot，四种取数方式进入 Request。
- 普通引用和 GET DATA 查询统一读取本次原始/派生序列。
- 纯值或取数方式变化复用 Plan；只重新准备受影响的派生数据。
- 删除旧的 Plan 内固定手工原始值路径。

### 阶段 4：外部数据显式 Reload 与 Plan 解耦

- 来源公式或映射参数变化仍重建 Plan；文件内容 Reload 只建立新 DataSnapshot 并重算必要派生数据。
- 后续 Request 使用新快照，活动/历史 Request 不变；首版采用显式 Reload，不自动监听文件。
- 文件形状与 DataLayout 不一致时明确失败；自动推断并修改模型形状不属于 Reload。
- 加载上下文、路径基准、取消和错误进入快照准备边界，不再依赖无关 Plan 重建顺便刷新。

### 阶段 5：整体收口

- 清理旧字段、旧绑定、重复校验和过渡分支，统一设计、注释、NEWS、示例与 profile 文档。
- 复核普通 Run、Live、Snapshot、Interactive、Sensitivity、Monte Carlo、undo/redo、QDS 重开、取消和销毁。
- 完成固定性能对照及 Release 后 Debug 全量回归，停止等待最终审核。

## 4. 验收边界

### 正确性

- 用统一矩阵验证每类编辑是否推进 definition/plan revision、是否要求 evaluation、是否实际重建 Plan。
- 独立/内联 Lookup、原始/派生/外部 Data、GET DATA、数组/NA 和既有黄金结果保持一致。
- 内部和外部数据使用相同形状契约；时间样本变化与数组形状变化有明确不同结果。
- 同一 Plan 的多个 Request 使用不同快照/输入时互不污染；undo/redo、取消和后续文件变化不改变已发布请求。
- 显式外部 Reload 后新 Run 使用新内容，旧 Run 不变；来源定义变化仍实际重编。

### 性能

- 记录 SimulationPlanCacheKey 命中/重建次数、数据读取/校验/派生准备次数、Worker/发布数、热循环调用数、分配/共享和 checksum。
- 纯值编辑和文件 Reload 不再完整重编；派生成本与积分 self-time 分开报告。
- 无 Lookup/Data 模型无额外热循环查找；相同快照多 Run 无重复深复制。没有热点证据时不增加复杂缓存或内容哈希体系。

### 门禁

每阶段依次完成实现、完整专项测试、可重复 profile、Release 后 Debug 全量回归和自我审核，然后停止。提交、合并、推送及进入下一阶段均需明确授权。

## 5. 非目标与停止规则

- 不把所有 Data 函数或数组形状机械输入化，不让文件内容直接修改模型结构。
- 不实现 Lookup 备选表 UI、Data 参数角色、完整 Runs Compare、自动外部重载或新文件格式能力。
- 不允许可变共享 Plan、运行期按名称查输入、第二套可写 DataSeries 权威或长期平行执行路径。
- 证据改变分类、形状权威或所有权时，先更新顶层设计与本计划并重新评审，不继续推导实现。

## 6. 实施过程记录

- 阶段 0 生产修改前已前台运行 `profile-simulation 1000` 和 `profile-live-simulation 30 2000`。主基线覆盖普通 Euler/RK4、数组、Lookup、宏、随机函数、状态函数和初始化的每步/每求值成本及 checksum；缓存编译数与 Live 计数仅为辅助。原始结果见 [仿真执行结构与运行值重构 Profile](../profile/simulation-value-inputs.md)。
- 阶段 0 细化为 Core `SimulationEditEffects`、DocumentController 统一效果应用和 SimulationController 私有 `SimulationPlanCacheKey`。不提前引入 DataSnapshot，不提取只有包装作用的 PlanCache 类。
- 阶段 0 回归重点为 BoundaryCheck 定义变化的实际 Plan 重编/undo/redo，以及 Assertion Checking OFF→ON→OFF→ON 的缓存变体和 revision 不变量。
- 阶段 0 已新增 Core `SimulationEditEffects`，普通 ChangeSet 与专用定义/设置/reset 统一经 DocumentController 应用效果；SimulationController 以一个 optional `SimulationPlanCacheKey` 取代分散缓存字段，没有新增独立 PlanCache 或 AssertionPlan。
- BoundaryCheck 新回归在旧实现上确认失败，修复后普通编辑、Checking 开启、undo/redo 均实际重编并恢复正确检查结果；断言缓存变体、Lookup/Data revision 和 Live 专项全部通过。
- 修改后执行两轮 `profile-simulation 1000` 和一轮 Live 同场景复核。所有确定性 checksum、样本数、Worker/发布/编译计数保持不变；随机 breakdown 未固定种子，其跨轮 checksum 不作相等要求。原始逐场景结果及固定种子随机场景约 2.5% 的耗时差异已保留，不宣称优化收益，不修改积分 hot loop。
- 阶段 0 最终 Release 与 Debug 均构建 all-test-targets 并通过完整 CTest 60/60。自审确认旧缓存字段和 App 本地分类已删除，未提前引入 DataSnapshot/DataLayout。
- 用户审核后阶段 0 提交为 `eda744d Unify simulation plan invalidation`，并明确授权继续阶段 1；未合并、未推送。
- 阶段 1 生产修改前已补充 `profile-data 10000` 与 `profile-external-data 1000` 基线，记录原始/数组采样、bound Run、派生准备、真实文件加载和数组外部 Run 的时间、checksum、分配及文件计数，详见 Profile 文档第 7 节。
- 阶段 1 详细设计确定为 Plan 内固定 DataLayout + 编译结果共享发布不可变 DataSnapshot；所有执行类型显式传递快照，不保留 Plan-only Runner。Document 与 DataCompiler 共用 Core 形状校验，手工、外部和派生序列进入快照前均受同一契约约束。
- 阶段 1 保持现有编辑重编和外部加载频率，不提前实现阶段 2–4 的值通道或 Reload；测试覆盖来源类型 × 布局/NA × 查询/积分 × Run 类型 × 所有权/缓存场景。
- 阶段 1 已实现 Core `DataSnapshot`、Plan `DataLayout` 和统一 `dataSeriesMatchesLayout`；普通 Data 引用、阶段采样与 GET DATA 查询均按固定下标读取快照。Runner、Interactive、Sensitivity、Experiment 及 App Request 全部显式传递/共享快照，Plan-only Runner 已删除。
- 自审发现 ExpandedModel 仍复制 rawSeries，虽已不被执行读取但违反单一事实约束；随后删除该字段、访问器及 MacroExpander 赋值，不保留兼容旁路。现行设计文档和 architecture/simulation-ui/stateful-functions/vensim-xmile-mapping 的相关旧 DataPlan 描述已同步更新。
- 新增快照空状态、越界只读查询、Document 编辑后旧快照保持、不同编译快照独立、标量/数组/NA 布局契约，以及含 Data 的 Sensitivity 三次扰动 Run 和 Experiment baseline + 两 case 的真实数值回归；既有 Data/外部、Live/Interactive、Worker 取消/reset/销毁和 QDS 场景全部保留。
- 阶段 1 所有确定性 checksum、分配次数、文件读取/解析、Plan 编译和 Live 发布计数保持不变，运行期零文件 I/O。墙钟时间出现全场景同步大幅波动，冷却复测仍未形成稳定环境；全部五轮主结果和异常结论已记录在 Profile 第 8 节，不宣称优化收益或局部稳定回退。
- 阶段 1 最终 Release 与 Debug 均重新构建 all-test-targets 并通过完整 CTest 60/60；Release 的所有 profile 目标也已构建。自审确认 DataPlan/dataPlans、Plan-only Runner 和 ExpandedModel rawSeries 均已删除，没有新增 Data 参数角色、Lookup 值通道、外部 Reload、自动监听或新 UI。当前改动未提交、未合并、未推送。
- 用户要求重新 profile 后，在未改代码的情况下追加第 6–8 轮。直接 Data 第 7 轮回到基线附近，但普通积分异常在不同场景和同一轮不同阶段间跳变；冷却单独复测仍未消除。全部原始主结果及 Live 复核已追加到 Profile 第 9 节，checksum 和结构计数保持，不作选择性性能结论。
- 继续按用户要求建立 `eda744d` 临时 Release worktree，以 A→B→B→A 顺序交错运行阶段 0 与当前版本。主要积分、Data bound Run、外部 Run 和 Live 均与基线重合；derived_compile 因统一校验约高 1.7–3.2%，分配不变。Lookup/时间输入保留 3–5% 小幅观察项，不做无热点证据的优化。完整结果见 Profile 第 10 节；临时 worktree/build 在记录后清理。
- 用户审核后阶段 1 提交为 `3522d13 Separate simulation data snapshots from plans`，并明确授权继续阶段 2；未合并、未推送。
- 阶段 2 详细设计确定为 Plan LookupLayout + Request SimulationLookupValues，所有独立/内联/运算/Random/Conveyor/Queue 路径统一下标读取。已有表值和类型变化不推进 planRevision，内联添加/移除仍重编；旧 Run 过期规则不变。
- 阶段 2 数据准备以当前 Document 的 Lookup/Literal 值和缓存外部原始序列重建完整 DataSnapshot，仅输入变化时执行，不重读文件。IO 单一详细编排保留原始外部序列，Request 同时固定 Lookup/Data；不提前实现命名表、参数角色、逐 case Lookup 扰动或增量派生。
- 阶段 2 首轮 Controller 回归发现 QDS 编译副本与当前 Document 的 EntityId 不保证一致，按 ID 重取 Lookup 失败。设计补充为 LookupLayout/DataLayout 同时保存 nameKey，跨 Document 准备只按 nameKey 对齐；EntityId 限同一 Plan 内部，名称变化仍重编 Plan。该边界先于对应修复写入设计。
- 阶段 2 已实现 SimulationLookupValues、LookupLayout 和全部固定下标求值路径；ExpandedModel 不再保存 LookupDefinition。已有表值/类型变化只推进 definitionRevision，内联添加/移除仍推进双 revision；Request、Interactive、Sensitivity、Experiment 均显式共享 LookupValues。
- SimulationController 以 Lookup/Literal 输入相等性控制完整 DataSnapshot 重准备，IO 详细编译结果缓存原始 externalSeries。端到端测试证明同时修改 CSV 与 Lookup 时新 Run 使用旧 CSV + 新 Lookup，Plan 编译数保持 1，无输入变化不重复准备。
- 专项覆盖同一 Plan 换值的独立/内联数组、Lookup 运算、固定种子 Random Lookup、Conveyor、Queue、派生 Data 和旧输入隔离；TestSimulationController 24 项、TestLiveSimulation 16 项、TestDataCompiler 8 项、Interactive 97 项及外部/敏感性/实验专项全部通过。
- 阶段 2 以 `3522d13` 临时 worktree 完成 A→B→B→A 交错 Profile：普通积分、Lookup、Data/外部 Run 与基线重合；Live 混合编辑编译数 31→16，总耗时约降低 22–27%，checksum 不变。结果见 Profile 第 11 节，临时目录随后清理。
- Debug all-test-targets 构建并通过完整 CTest 60/60。Release 首轮 CTest 58/60；editor-commands 的 PNG/文本复制及 editor-sensitivity-dialog 报告复制均因系统 `OpenClipboard` COM 0x800401d0 失败，原样短重试仍失败，未修改无关测试或生产代码。
- 剪贴板释放后，原样运行四项失败场景全部通过，随后完整 Release CTest 60/60 通过；确认首轮失败仅为 Windows 剪贴板临时占用。阶段 2 门禁全部完成，用户明确批准提交并继续阶段 3；未合并、未推送。
- 阶段 2 提交为 `be4c149 Move lookup values into simulation requests`，随后按用户授权开始阶段 3；未合并、未推送。
- 阶段 3 详细设计确定为 Request DataOptions + 单一 DataCompiler 增量准备。Plan 不再固定 Data mode；原始值/mode 只推进 definitionRevision，结构组合修改仍推进双 revision。
- 增量复用以同一 Plan 的旧 Snapshot/DataOptions/Lookup/Literal 为只读基线，按现有 Data-only DAG 判断依赖序列及依赖 mode；Lookup/Literal 变化保守重算全部派生项，不新增第二套依赖图、原始值容器或派生算法。准备结果记录派生/复用节点数，供测试和 Profile 验证。
- 阶段 3 已实现 Request DataOptions、全部执行类型显式传参和 Data 值/mode 的 definition-only 编辑分类；DataLayout/ExpandedVariable 旧 mode 字段已删除。Controller 以 definitionRevision 和当前输入触发准备，无变化不准备，结构组合修改仍重编。
- 新正式场景覆盖无变化全复用、叶值/mode、派生节点自身 mode、Lookup/Literal 全量派生、数组、NA、空序列转非空、旧 Request 隔离及外部+手工 Data 混合。TestDataCompiler 10 项、Controller/Live/Interactive、Data 查询、外部、Sensitivity/Experiment 等 15 项相关 CTest 全部通过。
- 阶段 3 Profile 首轮发现完整编译也无条件写增量复用哈希，导致 derived_compile 每次多 2 次分配、184 字节；将复用状态限制在允许增量复用的准备后，分配恢复为基线 4100000 次/377200000 字节，checksum 不变。增量准备输出实际派生/复用计数，Live Data/Lookup 混合编辑编译数由 16 降为 1，发布/图表计数和 checksum 不变；墙钟环境波动不作收益结论。
- Release all-test-targets 与 all-profile-targets 构建通过。首轮 Release CTest 仅 lognormal 随机分布统计偏差 0.0217769 超过 0.02 阈值，原样专项重跑通过；随后完整 Release CTest 60/60 通过，未修改随机代码、阈值或无关测试。
- Debug all-test-targets 构建及完整 CTest 60/60 通过。新增 Data/Lookup 诊断的中文 TS 已同步，Release 与 Debug 均生成 845 条已完成翻译，Release simplifiedChineseTranslation 和 Debug 全量中的对应场景通过。
- 最终自审确认 DataLayout/ExpandedVariable 旧 mode、Plan 内 DataSeries/LookupDefinition 和旧执行入口无残留；DataOptions/DataSnapshot 不可变，准备基线仅在同步调用栈使用，Request/Interactive/Worker 寿命由 shared_ptr 保证。临时 Profile worktree/build/结果目录已清理，标准 Release/Debug 构建保留。阶段 3 未提交、未合并、未推送，停止等待用户审核。
- 用户审核后阶段 3 提交为 `8825dc3 Move data values and options into simulation requests`，并明确授权继续阶段 4；未合并、未推送。
- 阶段 4 详细设计确定为 Simulation 菜单显式 Reload External Data + Controller 原子重载。仅普通空闲状态可用；缓存有效时 IO load + Core prepare，不编译 Plan，无缓存/结构变化委托统一完整准备且同次只加载一次。
- Reload 成功不推进 revision、不写 Document、不自动建 Run，后续请求使用新快照；失败/取消保留旧缓存。旧历史结果不变，纯文件内容不进入 Current/Outdated 或 `.qdsrun` 归档。本阶段不做自动监听、活动 Live 自动重载或外部内容 Compare。
- 阶段 4 已实现 Controller 原子 Reload 和 Simulation 菜单动作。有效缓存只执行 IO load + Core prepare；无缓存/结构变化走完整准备。成功/相同内容/无来源、无缓存、结构重编、非法值、文件删除后旧缓存恢复、Busy/Live/Interactive 守卫均有正式断言。
- 真实 MainWindow 端到端 Run → 修改 CSV → Reload → Run 通过，菜单顺序和 Live 禁用状态通过。TestSimulationController 25 项、TestExternalData 9 项及相关 Core/Live/Interactive/Sensitivity/Experiment 回归通过。
- 阶段 4 以 `8825dc3` 临时 worktree 完成 A→B→B→A Profile：普通积分、Data、既有外部 Run 与基线重合，checksum 和分配不变。Reload unchanged 两轮为 0/2 派生/复用、准备约 3.8 μs/次；changed 为 1/1、准备约 30 μs/次，每次均只读取/解析一次，结果见 Profile 第 13 节。
- Release all-test-targets/all-profile-targets 构建和 CTest 60/60 通过；Debug all-test-targets 构建和 CTest 60/60 通过。848 条中文翻译全部完成。
- 最终自审确认 Reload 只在局部加载/准备成功后提交缓存，失败及取消不修改旧输入；没有自动文件监听、mtime 判断、活动 Live 重载、外部内容 Run 归档或 Compare 扩张。临时 Profile 目录已清理。阶段 4 未提交、未合并、未推送，停止等待用户审核。
- 用户审核后阶段 4 提交为 `68e7506 Add explicit external data reloads`，并明确授权继续阶段 5；未合并、未推送。
- 阶段 5 收口范围固定为：审计并删除已证实无用的旧声明/字段/旁路，修正仍描述 Plan 内 Lookup/Data 值或仅编译加载的旧文档，复核 Request/Worker/Interactive 寿命、QDS/QDSRun、undo/redo、取消和全部执行类型；不新增 UI、格式、参数角色或实验能力。没有证据时不做生产改写。
- 审计未发现 DataPlan、Plan 内 DataSeries/LookupDefinition、旧 Runner 或第二套值权威；仅删除 Binding.h/ExecutionPlans.h 两份无用 LookupDefinition 前置声明。call-resolution、lookup、simulation、simulation-ui、random-functions、sfd-item-architecture、data-and-na、external-data 和 architecture 的旧描述已同步为固定下标 + Request 值及显式 Reload。
- 最终两轮 Profile 覆盖普通积分、Data、外部加载/Run、Reload 和 Live；所有 checksum、分配、编译、派生/复用、文件及图表计数保持。结果见 Profile 第 14 节，没有新增性能优化。
- 最终 Release all-test-targets/all-profile-targets 构建通过。首轮 Release CTest 仅既有 connectorAnnotationTools 的异步 executed 状态未置位，原样专项重跑通过，随后完整 Release CTest 60/60 通过；未修改无关连接工具或测试。Debug all-test-targets 构建及完整 CTest 60/60 通过。
- 整体自审确认 Plan 只拥有执行结构，Document 是当前定义唯一可写权威，Request 固定 DataSnapshot/DataOptions/Lookup/Literal，手工/外部/派生 Data 共用同一准备与布局校验；普通 Run、Live、Interactive、Sensitivity、Experiment、QDS 重开、undo/redo、取消和销毁路径均经全量回归。没有新增命名备选表、Data 参数角色、自动文件监听、完整 Runs Compare 或新格式。
- 用户最终审核后明确授权阶段 5 提交、合并到 master 并推送；计划文件按规则标记为 `-done` 并同步全部引用，实际提交与合并标识由 git log 记录。
