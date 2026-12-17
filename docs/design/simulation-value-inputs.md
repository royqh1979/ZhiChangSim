# 仿真执行结构、运行值与数据快照顶层设计

状态：顶层方案已评审，阶段 0–5 均已完成；全部专项测试、Profile、自我审核和 Release/Debug 全量门禁通过，计划已通过最终用户审核。当前版本已将 DataSeries、DataInterpolationMode 和 LookupDefinition 移出 SimulationPlan，分别由 DataSnapshot、SimulationDataOptions、SimulationLookupValues 固定到 Request；后续生命周期阶段 A 已把外部文件改为按分析自动加载并移除手动 Reload，阶段 B 已把派生 Data 迁移到 Run DataInitializer。当前规则见 [分析数据生命周期设计](analysis-data-lifecycle.md)；[Lookup 参数目标](lookup-parameters.md) 的独立命名备选表/QDS/普通 Run，以及 Lookup Model Parameter 初始 Current choice/定义与设置 UI 已实施，单元素 ComboBox、混合 Parameter Panel 与 Live 选择已实施，Run 选择持久化与 Apply/Compare 已实施，Monte Carlo Fixed/Weighted Choices 已实施，Sensitivity 分类对照尚未实施。Interactive 会话内 Lookup 固定，不实现 LookupShock。本文第 7 节以后保留各历史阶段的实施约定，其中显式 Reload、编译期派生结果和增量准备基线不再代表现行行为。现阶段行为见 [Lookup 设计](lookup.md)、[Data 与 NA 设计](data-and-na.md) 和 [外部数据设计](external-data.md)。实施记录见 [仿真执行结构与运行值重构完成记录](../history/2026-12-16-simulation-value-inputs-done.md)。

## 1. 目标与原则

将“执行结构”“实际数据内容”和“本次运行值”分开，统一 Plan 重建判定及内部/外部 Data 的执行接口，同时保持多 Run、Live 和实验 Worker 的输入隔离。

- Plan 始终不可变，只在执行结构或编译选项变化时重建。
- Document 保存当前模型定义和默认数据；Request 固定一次执行所需的全部对象。
- 手工原始和外部分析 Data 的取得方式不同，但进入 Runner 前形成同一种不可变 DataSnapshot；派生 Data 在 Run 初始化时加入该次执行私有快照。
- 数组形状属于模型结构，数据快照不能修改形状；时间样本数和数值变化不属于形状变化。
- 运行输入通道不自动等于 Model Parameter 角色，也不自动放开 Apply、Compare、Sensitivity 或 Monte Carlo。

## 2. 对象职责

| 对象 | 唯一职责 |
| --- | --- |
| Document | 当前模型结构、默认 Lookup/Data、来源定义和受控编辑状态 |
| SimulationPlanCacheKey | 判断执行结构是否可复用，包括模型 Plan revision 和真实编译选项 |
| SimulationPlan | 公式 AST、槽位、DataLayout、依赖图、调度和外部来源结构，不保存可写运行状态 |
| DataSnapshot | 分析/Request 共享时承载手工原始与外部数据；Run 初始化后由该次执行私有持有并加入派生数据 |
| SimulationRunRequest | 固定 Plan、DataSnapshot、DataOptions、Lookup/Literal 值和运行选项，保证 Worker 寿命 |
| Runner | 初始化时一次绑定固定槽位，执行采样、查询和积分 |
| SimulationRun | 不可变历史结果；本重构不自动扩张为完整输入归档 |

SimulationPlanCacheKey 的依赖分类应由 Core 的编译使用语义提供权威，App 负责保存 revision 和调用统一准备入口，不再由多个 UI 编辑路径各自猜测 Core 依赖。

## 3. 输入、选项与结构分类

| 内容 | 目标归属 | Plan 重建 |
| --- | --- | --- |
| Lookup/Data 名称、元素类型、维度、数组形状 | Plan 结构 | 是 |
| 普通公式、内联 Lookup 位置、函数调用关系 | Plan 结构 | 是 |
| 派生 Data 方程、Data-only DAG、TIME SHIFT/CUMULATE 等结构运算 | Plan 结构 | 是 |
| GET DIRECT DATA 来源公式、路径字符串和区域映射参数 | Plan 结构 | 是 |
| Macro、Assertion 定义和当前 SimulationSettings | 按现有结构语义处理 | 是 |
| Assertion Checking 等执行 AST 编译选项 | SimulationPlanCacheKey | 是，但不推进模型 revision |
| 独立/内联 Lookup 的 X/Y 表值 | Request 输入 | 否 |
| Lookup Continuous/Extrapolate/Discrete | Request 选项 | 否 |
| 手工原始 DataSeries，包括空序列和 NA | DataSnapshot 内容 | 否 |
| Data Interpolate/HoldBackward/LookForward/Raw | Request 选项 | 否 |
| 外部文件实际内容 | DataSnapshot 内容 | 否；每次新分析建立新快照 |
| 派生 DataSeries | Run 私有 DataSnapshot 的初始化结果 | 否；每个 Run 使用自己的初始输入生成 |
| Literal Values、Interactive 当前值等既有运行值 | 各自既有通道 | 否 |
| 布局、View、Layer、Parameter range、实验界面配置 | 非执行结构 | 否 |

纯值/选项变化仍发出 `evaluationRequired`。本重构暂时保留现有 `definitionRevision` 和 Run Current/Outdated 规则：Plan 可复用不等于历史 Run 自动保持 Current；参数角色另行评审。

## 4. DataSnapshot 与形状管理

手工原始 Data 和外部文件 Data 在分析准备阶段统一校验；派生 Data 在 Run 初始化阶段使用同一布局契约：

```text
Document 手工值 ────────────┐
ExternalDataLoader ─────────┼─→ 原始/外部统一校验 → 分析 DataSnapshot
                            │          ↓
Request Literal/Lookup ─────┴─→ Run DataInitializer → Run 私有 DataSnapshot
```

- ExternalDataLoader 继续负责路径、解码、区域映射和文件诊断；Core 不反向依赖 IO。
- Plan 中的 DataLayout 是形状权威。所有来源都使用同一核心校验，实际序列必须符合声明的 dimensions/shape。
- 快照形状不兼容时，数据准备失败并给出诊断，不静默改变 Plan，也不以普通 Reload 修改 Document。
- 文件推导维度、修改数组形状或重新映射模型属于显式结构导入/编辑，必须推进双 revision。
- 时间样本数量、时间位置和数值变化只产生新快照；现有 DIRECT 固定区域映射协议不因统一接口而自动改成形状推断。
- 新分析只替换后续 Request 使用的快照；已发布 Request 和历史 Run 不变。同一分析内多 Run 共享，不做自动文件监听或仅凭 mtime 宣称内容一致。

## 5. 统一执行准备与 Plan 重建

所有普通 Run、Live、Interactive、Sensitivity 和 Experiment 使用同一准备入口：

```text
SimulationPlanCacheKey 变化 → 编译新 SimulationPlan
新分析/数据来源变化/相关输入变化 → 准备新 DataSnapshot
建立 Request → 固定 Plan + DataSnapshot + DataOptions + Lookup/Literal/选项
Runner 初始化 → 必要时生成 Run 私有派生 Data，再按固定下标/指针一次绑定
```

- 没有缓存、Document reset 或上次编译失败时仍按无可用 Plan 处理。
- 编译失败、数据准备失败、取消和空数据保持不同诊断。
- 不把所有变化合并为一个大 revision，也不默认对所有文件或模型计算内容哈希。
- 历史 Run 的结果保持不可变；完整差异分析需要的 Plan/Data 内容身份和 `.qdsrun` 扩展另行评审。

## 6. 性能与范围边界

- 纯值/选项编辑和外部内容更新应复用执行 Plan；分析启动支付数据读取和原始布局校验成本，含派生 Data 的每个 Run 支付必要初始化成本。
- 热循环不得新增按名称哈希查找、锁或共享 Plan 写入。
- 相同 Plan/DataSnapshot/输入应由多个 Request 共享；不得为每个 Run 无条件深复制大型序列。
- Profile 分别记录 Plan 编译、数据读取/准备、派生计算、积分和内存共享，不以总墙钟时间代替热点证据。

本重构不实现命名备选 Lookup、Lookup 下拉框、Data Model Parameter、新的 Sensitivity/Monte Carlo 扰动类型、完整 Runs 差异分析、自动文件重载、文件形状自动改模、Excel/VDF 支持或新 Data 函数。

## 7. 阶段 0 实施约定

- Core 提供 `SimulationEditEffects` 及 `simulationEditEffects(ElementChangeRecord)`，统一返回 `definitionChanged`、`planChanged` 和 `evaluationRequired`。Core 直接消费既有 ChangeSet 元素快照，不依赖 App；DocumentController 只聚合并应用效果。
- BoundaryCheck 实际变化与 Conditional Assertion 定义变化一致，推进双 revision 并请求重新求值；相同快照不产生影响。启用 Checking 后必须实际编译进新 Plan，不能只改变计数器。
- Macro、Conditional Assertion、SimulationSettings 和 reset 继续使用各自权威编辑命令，但双 revision 与通知统一经过 DocumentController 的同一效果应用入口，不分别维护计数规则。
- `SimulationPlanCacheKey` 是 SimulationController 私有缓存值，只包含 `modelPlanRevision` 和 `assertionCheckingEnabled`。缓存保存一个键和一个 Plan；开关来回切换仍按当前行为重编，不建立双变体缓存或独立 AssertionPlan。
- CacheKey 替换分散的 cached revision/Checking 字段。无缓存、reset 和编译失败仍由缓存对象状态处理；Request/Runner 不读取 CacheKey，QDS/QDSRun 不保存它。
- 阶段 0 不改变 Lookup/Data 值仍推进 planRevision、外部文件不在缓存键中、Run Current/Outdated 和 Worker 生命周期等其它现有语义；这些问题由对应后续阶段处理。

## 8. 阶段 1 实施约定

### 8.1 发布对象与固定槽位

- `SimulationPlan` 以 `DataLayout` 列表保存每个 Data 的稳定下标、owner、ownerSlot、维度、形状和本阶段仍固定编译的取数方式，不再保存任何 DataSeries。既有 ArrayLayout 继续服务普通变量；DataLayout 是 Data 样本校验的直接契约，Document 仍是形状的来源权威。
- `DataSnapshot` 是编译成功后发布的不可变值对象，只保存与 DataLayout 同下标对齐的 DataSeries 列表。公开查询只返回 const 序列或空指针，不提供替换、追加或非 const 容器；空模型也发布空快照，不用 null 区分“无 Data”和“准备失败”。
- `SimulationCompileResult` 在成功时同时给出 Plan 和 `shared_ptr<const DataSnapshot>`，失败或取消时不发布半成品。DataCompiler 仍按 Document EntityId 组织来源和派生工作，最终由统一编译入口依 ExpandedModel 顺序登记布局并排列快照，避免 Binder、Runner 各自建立索引。
- Snapshot 不保存另一份形状权威，也不提供绕过准备校验的公共构造。阶段 1 只允许同一编译结果中的 Plan/Snapshot 组合；后续值通道必须通过正式准备入口建立同布局的新快照，不能由调用方拼装未校验序列。

### 8.2 统一形状校验

- Core 提供单一的 `dataSeriesMatchesLayout(series, dimensions, shape)`，Document 编辑和 DataCompiler 都调用它。标量、数组、空序列、标量 NA、数组元素 NA 的既有规则不变。
- 手工原始、外部加载和派生序列都在进入快照前通过同一校验；外部布局错误继续报告 `invalid-external-data-layout`，非法派生结果使用 Data 编译诊断，不回写 Document 或改变形状。
- DataCompiler 不再保留外部专用校验副本。Loader 仍只负责文件和区域映射；Runner 不判断来源、不重新推导形状，也不在每次采样时重复校验整个序列。

### 8.3 执行与所有权

- SimulationRunner、SimulationExecution 和 InteractiveSimulationSession 必须显式接收 DataSnapshot；删除只传 Plan 的 Runner 构造入口。Sensitivity 和 Experiment 在同次计算的所有 Run 中只读共享同一快照，不为每个 case 复制序列。
- App 的 Plan 缓存同时保存对应快照；SimulationRunRequest 和 ExperimentRunRequest 以 shared_ptr 固定二者。缓存键不变时二者一起复用，重编或 reset 时一起失效，不能出现新 Plan 配旧快照。
- Interactive Session 的非拥有 Plan/Snapshot 引用由 Controller 中同寿命的 shared_ptr 保证；普通 Runner 和同步实验只要求在调用栈内由 Request/编译结果拥有。已发布 Worker、活动 Interactive 和后续 Document 编辑互不修改对方数据。
- EvaluationContext 分别持有 Plan 的 DataLayout 和当前 Request 的 DataSnapshot。普通 Data 引用、阶段采样和 GET DATA 查询都按同一下标读取快照；运行期保持零文件 I/O，也不新增名称查找。

### 8.4 阶段边界与验收矩阵

本阶段仍因 Lookup/Data 内容或取数方式编辑推进双 revision 并重新编译；不提前实现纯值复用、外部显式 Reload、Request Lookup 或 Data 参数角色。

测试矩阵必须覆盖：

1. 无 Data、手工标量/数组、空序列、标量/元素 NA、派生 DAG 和特殊 Data 函数；
2. 外部标量/数组及错误布局，手工和派生序列使用同一布局契约；
3. 普通引用、GET DATA、Interpolate/HoldBackward/LookForward/Raw、Euler/RK4；
4. 同一快照的多个 Runner、Sensitivity/Experiment 多 case、Live 和 Interactive 初始化/推进/回放；
5. 编译后修改 Document 不影响旧 Plan/Snapshot，新编译使用新内容；缓存命中、重编、reset 和 Worker 发布后所有权一致；
6. QDS 重开、undo/redo、取消和既有诊断保持原语义。

同场景 profile 必须复核普通积分、Data bound Run、派生准备、外部加载/数组 Run 和 Live，比较 checksum、编译/读取次数、分配及共享快照下的多 Run 成本。

## 9. 阶段 2 实施约定

### 9.1 LookupLayout 与 SimulationLookupValues

- Plan 按 ExpandedModel 顺序为每个独立 Lookup 和每个已存在的内联 Lookup 分配稳定下标，只保存 owner EntityId、nameKey 及 EntityId → 下标映射，不保存 LookupDefinition。ExpandedVariable 只保留是否存在内联定义的结构标记，不再携带表值。EntityId 只用于同一 Plan/编译 Document 内部；Controller 的 QDS 编译副本与当前 Document 不保证 EntityId 一致，跨 Document 准备一律按 nameKey 对齐。名称或引用关系变化会推进 planRevision，因此同一缓存 Plan 的 nameKey 是稳定身份。
- `SimulationLookupValues` 是与 LookupLayout 同下标的不可变 LookupDefinition 列表。编译成功时发布默认值；`prepareSimulationLookupValues(plan, currentDocument)` 可在同一 Plan 上固定当前 Document 的表值和类型。公开读取只返回 const 指针，列表支持值相等比较，不提供修改通道。
- LookupCallNode 保存固定下标而不是 Plan 内定义指针。普通独立调用、LOOKUP EXTRAPOLATE/FORWARD/BACKWARD/AREA/INVERT/SLOPE 和 RANDOM LOOKUP 均通过 EvaluationContext 的当前 SimulationLookupValues 解析。
- 内联 Variable/Flow 的 CompiledElementFormula 保存固定下标，四个标量/数组输出分支统一使用该次 Request 的表值；ConveyorStatePlan 和 QueueStatePlan 同样保存 profile 下标，不在 Run 拷贝中保存 Plan 内指针。
- VECTOR LOOKUP 从数值参数临时构造表，不属于模型 LookupLayout；通用无 Plan 求值继续使用 LookupReader。二者不建立平行 Request 通道。

### 9.2 编辑与 Plan 失效

- 独立或内联 Lookup 已有定义的 X/Y 表值及 LookupKind 变化：推进 definitionRevision、发出 evaluationRequired，但不推进 planRevision。旧 Run 仍 Outdated，新 Run/Live 使用新值，Plan 编译计数不变。
- 内联 Lookup 添加或移除改变求值结构，推进双 revision 并重编 Plan；独立 Lookup 元素创建、删除、名称或引用关系变化也仍按结构编辑处理。
- 相同 Lookup 快照不推进 revision、不请求重新求值。普通编辑和 undo/redo 使用同一规则。
- 独立 Lookup 命名备选表、Lookup Model Parameter、下拉框、Apply/Compare Lookup 均已实施，选择身份和显示名进入 `.qdsrun` 输入归档；LookupDefinition 完整表集合仍不归档，Sensitivity/Monte Carlo Lookup 扰动留待分类实验阶段。

### 9.3 Request 与派生 Data 准备

- SimulationCompileResult 同时发布 Plan、DataSnapshot 和 SimulationLookupValues。Runner、Interactive、Sensitivity、Experiment 和 App Request 显式传递/共享 LookupValues，删除依赖 Plan 内默认表的执行入口。
- Core 提供 `prepareSimulationDataSnapshot(plan, currentDocument, externalSeries)`：调用同一 DataCompiler 和 DataLayout 校验，以当前 Document 的 Lookup/Literal 值重新计算原始/派生序列，并按 DataLayout nameKey 找到当前序列后排入既有 Plan 下标。DataLayout 同样保存 nameKey，不能拿编译副本 EntityId 直接索引当前 Document。数据结构不兼容或名称缺失时返回诊断，不发布半成品。
- IO 详细编译结果保留同次加载的原始 externalSeries；既有 `compileSimulationWithExternalData` 作为该单一编排入口的轻量包装，不复制加载逻辑。App 缓存原始外部序列，仅供后续数据准备复用，运行期仍零文件 I/O。
- SimulationController 在 Plan 准备后固定当前 LookupValues 和 LiteralValues。二者与上次数据准备相同则复用 DataSnapshot；不同则用当前 Document 和缓存外部原始序列重新准备完整 DataSnapshot。阶段 2 不做依赖子集增量准备。
- Request 同时持有 LookupValues 与 DataSnapshot，确保派生 Data 和普通公式看到同一份 Lookup 当前值。Sensitivity/Experiment 的 Lookup 值在同次 Request 的所有 case 中固定；本阶段不扩大为逐 case Lookup 扰动或重设计 Literal 派生实验。
- Interactive Session 的 LookupValues 与 Plan/DataSnapshot 使用同一寿命规则；旧 Worker、历史 Run 和已发布 Request 不受后续编辑影响。

### 9.4 验收矩阵

1. 独立/内联 Lookup 的值、类型、添加/移除、no-op、undo/redo，分别验证双 revision、实际编译计数、Run Outdated 和 Live 刷新。
2. 同一 Plan 的两份 LookupValues 隔离普通调用、内联标量/数组、Lookup 运算、固定种子 RANDOM LOOKUP、Conveyor 和 Queue profile；旧输入结果不变。
3. 派生 Data 引用 Lookup 时，新 Request 同时更新 LookupValues/DataSnapshot，普通公式与 GET DATA 一致；Literal 输入变化重新准备，无变化不重复准备。
4. 外部 Data 与派生 Lookup 组合在值更新时不重读文件；缓存重编、reset、取消和 Worker/Interactive 销毁保持所有权。
5. 原始/派生/外部 Data、NA、数组、Euler/RK4、QDS 重开和既有黄金结果不回归。

Profile 使用阶段 1 交错基线方法，重点记录 Lookup 编译/求解、派生准备次数、外部文件读取、普通积分、Data bound Run 和 Live。纯 Lookup 值编辑应保持 Plan 编译数不变；不为消除必要的数据准备而引入内容哈希或可变 Plan。

## 10. 阶段 3 实施约定

### 10.1 Request DataOptions 与执行绑定

- 新增与 DataLayout 同下标的不可变 `SimulationDataOptions`，只保存每个 Data 的 `DataInterpolationMode`。`prepareSimulationDataOptions(plan, currentDocument)` 按 nameKey 固定当前 Document 的取数方式；编译成功时同时发布默认 DataOptions。DataLayout 和 ExpandedVariable 不再保存取数方式，Document 仍是其唯一可写权威。
- SimulationCompileResult 依次发布 Plan、DataSnapshot、DataOptions、LookupValues。SimulationRunRequest、ExperimentRunRequest、Runner、Interactive、Sensitivity 和 Experiment 显式固定/共享同一 DataOptions；普通 Data 引用按 Request 下标取 mode，GET DATA BETWEEN TIMES 继续使用函数参数指定的 mode，不被 DataOptions 覆盖。
- DataSnapshot 继续按 Plan 下标保存原始、外部和派生 DataSeries，不拆成第二套原始值容器，也不把 mode 混入序列值。旧 Request 的 Snapshot/DataOptions/LookupValues 保持不变；数组形状和 Data 公式仍属 Plan 结构。

### 10.2 编辑分类与准备触发

- 已有原始 DataSeries 或 DataInterpolationMode 实际变化推进 definitionRevision、发出 evaluationRequired，但不推进 planRevision；旧 Run Outdated，新 Run/Live 复用 Plan。Data 公式、元素公式、来源函数、维度、名称、类型及原始/派生来源切换仍推进双 revision。
- 同一命令同时修改 Data 内容/取数方式和结构字段时按结构编辑处理，不能被纯值规则提前吞掉。相同快照不推进 revision；普通编辑和 undo/redo 共用同一分类。
- Controller 缓存最近数据准备时的 definitionRevision、DataOptions、LookupValues 和 LiteralValues。definitionRevision 或任一运行输入变化时调用统一准备入口；完全无变化不准备。Plan 重编、reset 或编译失败不携带旧基线。

### 10.3 单入口增量准备

- `prepareSimulationDataSnapshot` 接收当前 DataOptions/LookupValues/LiteralValues，以及可选的只读准备基线。基线只在同一次同步调用中引用旧 DataSnapshot 和旧输入，不进入 Request，不形成新的长期权威；跨 Document 对齐仍只使用 Plan nameKey。
- DataCompiler 继续负责同一 Data-only DAG、诊断、求值和布局校验。增量准备先取得当前原始/外部序列，再按既有拓扑访问派生节点；不得为复用另建依赖图或另一套派生算法。
- 原始或外部节点的当前序列与基线相同则共享旧 DataSeries，不同则替换。派生节点只有在全部 Data 依赖的“序列内容和取数方式”均未变化、且 Lookup/Literal 输入未变化时才复用旧结果；否则用同一 derive 路径重算。节点自身 mode 不影响其派生序列，但其变化必须使下游依赖失效。
- Lookup 或 Literal 任一变化时保守重算全部派生 Data，原始/外部相同序列仍可共享；本阶段不做逐常量精细影响分析、内容哈希或按节点缓存多个历史版本。外部文件仍使用缓存 externalSeries，不因手工 Data 编辑重读文件。
- 准备结果记录本次实际派生节点数和复用节点数，供正式测试与 Profile 验证“只重算受影响分支”；这些计数不是另一份执行状态。任一诊断失败不发布半成品，旧缓存和旧 Request 不变。

### 10.4 验收矩阵

1. 原始标量/数组、空序列、样本时间变化、标量/元素 NA 和四种 mode：验证数值、双 revision、Plan 编译计数、Run Outdated、Live、undo/redo 和 QDS 重开。
2. 同一 Plan 的两组 DataSnapshot/DataOptions 隔离普通引用、GET DATA、Euler/RK4、Sensitivity/Experiment 和 Interactive；旧 Worker/Request 结果不受后续编辑影响。
3. 分支 Data-only DAG 分别修改叶值、叶 mode、中间节点 mode、Lookup 和 Literal，断言实际派生/复用节点数及结果；无关节点共享，受影响下游全部更新，失败诊断保持。
4. 原始值与公式/维度/来源同时变化、no-op、reset、缓存重编、外部 Data 与手工 Data 混合，验证结构重编优先且文件读取次数不变。
5. Profile 使用阶段 2 的交错基线，记录普通积分、Data bound Run、全量/增量派生准备、分配、编译/准备/复用计数和 checksum；不得只以 Live 总耗时声称增量准备有效。

## 11. 阶段 4 实施约定

### 11.1 显式入口与会话边界

- SimulationController 提供 `reloadExternalData(baseDirectory)`。Simulation 菜单在 Run 后增加 Reload External Data，工具栏不新增按钮、不设置快捷键；动作只在普通空闲状态启用。Controller 对 Busy、Live 或 Interactive 会话明确拒绝，用户需先停止会话，不在本阶段实现活动 Live 的自动中断/重启。
- Reload 使用调用方提供的当前模型目录解析相对路径，沿用 ExternalDataLoadContext、Reader、来源去重和既有诊断。同步加载期间不新增 UI 取消机制；IO 既有显式取消回调协议保持不变。
- Reload 不自动创建 Run、不改变 Run name/lastRun、不写 Document、不增加 undo 命令，也不推进 definition/plan revision。后续普通 Run、Sensitivity 和 Experiment 使用新快照；重新开启 Live/Interactive 时也固定新快照。

### 11.2 缓存有效时的原子 Reload

- 缓存 Plan 与 SimulationPlanCacheKey 有效时，Controller 直接以当前 Document 调用 `loadExternalData`，再以新 externalSeries、当前 DataOptions/Lookup/Literal 和旧快照基线调用同一 `prepareSimulationDataSnapshot`。不得通过完整 Plan 编译顺便刷新文件。
- 新加载和准备都先在局部结果中完成；成功后才一次性替换缓存 externalSeries/DataSnapshot 及对应输入，增加数据准备计数。Plan、编译计数和缓存键不变。相同文件内容允许显式重读，未变化序列和派生结果按阶段 3 规则共享。
- 文件打开、读取、UTF-8、解析、单元格、时间轴、数组布局或派生求值失败时，旧 externalSeries、DataSnapshot、DataOptions、Lookup/Literal、历史 Run 和状态内容保持可用；不发布半成品。取消同样不提交局部结果。
- 没有外部来源时不改变缓存或数据准备计数，作为成功 no-op；不伪造空序列覆盖现有数据。

### 11.3 无缓存、结构变化与历史结果

- 无可用 Plan、reset 后或缓存键失效时，Reload 委托统一完整准备入口；该入口可以建立新 Plan，并且同次只加载一次外部文件。来源公式、映射参数、数组形状或其它结构变化仍推进双 revision 并实际重编，不得用旧 Plan 强行套用新来源。
- 已发布 Request、活动/历史 Run 的结果不变。纯文件 Reload 不改变 Document 的 Run Current/Outdated 判定，旧 Run 仍可与其模型定义保持一致；本阶段不扩展 `.qdsrun` 外部内容归档、Compare Parameters 或完整 Runs 差异分析。
- Save As 只影响下一次显式加载使用的 baseDirectory，不改写来源字符串。普通缓存命中仍不自动读取文件，更不能以 mtime/size 代替 Reload。

### 11.4 验收矩阵

1. 有效缓存下修改 CSV/TAB 内容并 Reload：数值更新、编译数不变、准备数增加一次、同来源只读一次；普通 Run、Sensitivity/Experiment 后续请求使用新值，旧 Run 不变且 revision/undo 不变。
2. 相同内容 Reload、无外部来源、相对/绝对路径、空序列、NA、数组及外部+手工派生 DAG：验证共享/重算节点数、文件读取/解析和 checksum。
3. 文件缺失、非法 UTF-8/值/时间、错误数组形状和派生失败：Reload 返回失败并保留旧缓存可继续 Run；取消不发布部分结果。
4. 无缓存、reset、来源公式/映射/维度变化：统一入口实际重编且只加载一次；Busy/Live/Interactive 拒绝，菜单启停和真实 MainWindow Run → 修改文件 → Reload → Run 端到端通过。
5. Profile 区分文件读取/解析与快照准备，记录 changed/unchanged Reload 的总耗时、ns/次、派生/复用计数、文件次数和 checksum；普通积分、Data bound Run 与阶段 3 同场景复核，不把文件 I/O 波动当作 Core 优化。
