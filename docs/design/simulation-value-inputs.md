# 仿真执行结构、运行值与数据快照顶层设计

状态：顶层方案已评审，阶段 0 和阶段 1 已完成，其余阶段尚未实施。当前版本已将 DataSeries 移出 SimulationPlan，由编译结果共享发布 DataSnapshot；LookupDefinition 仍固定在 SimulationPlan 中，外部文件内容也仍随编译形成新快照，尚无独立 Reload 入口。现阶段行为见 [Lookup 设计](lookup.md)、[Data 与 NA 设计](data-and-na.md) 和 [外部数据设计](external-data.md)。实施计划见 [仿真执行结构与运行值重构计划](../history/2026-12-16-simulation-value-inputs.md)。

## 1. 目标与原则

将“执行结构”“实际数据内容”和“本次运行值”分开，统一 Plan 重建判定及内部/外部 Data 的执行接口，同时保持多 Run、Live 和实验 Worker 的输入隔离。

- Plan 始终不可变，只在执行结构或编译选项变化时重建。
- Document 保存当前模型定义和默认数据；Request 固定一次执行所需的全部对象。
- 内部、外部和派生 Data 的取得方式不同，但进入 Runner 前必须形成同一种不可变 DataSnapshot。
- 数组形状属于模型结构，数据快照不能修改形状；时间样本数和数值变化不属于形状变化。
- 运行输入通道不自动等于 Model Parameter 角色，也不自动放开 Apply、Compare、Sensitivity 或 Monte Carlo。

## 2. 对象职责

| 对象 | 唯一职责 |
| --- | --- |
| Document | 当前模型结构、默认 Lookup/Data、来源定义和受控编辑状态 |
| SimulationPlanCacheKey | 判断执行结构是否可复用，包括模型 Plan revision 和真实编译选项 |
| SimulationPlan | 公式 AST、槽位、DataLayout、依赖图、调度和外部来源结构，不保存可写运行状态 |
| DataSnapshot | 一次准备后不可变的实际 DataSeries 集合，统一承载手工、外部和派生数据 |
| SimulationRunRequest | 固定 Plan、DataSnapshot、Lookup/Literal 值和运行选项，保证 Worker 寿命 |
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
| 外部文件实际内容 | DataSnapshot 内容 | 否；显式 Reload 建立新快照 |
| 派生 DataSeries | DataSnapshot 中的准备结果 | 否；相关输入变化时重新准备 |
| Literal Values、Interactive 当前值等既有运行值 | 各自既有通道 | 否 |
| 布局、View、Layer、Parameter range、实验界面配置 | 非执行结构 | 否 |

纯值/选项变化仍发出 `evaluationRequired`。本重构暂时保留现有 `definitionRevision` 和 Run Current/Outdated 规则：Plan 可复用不等于历史 Run 自动保持 Current；参数角色另行评审。

## 4. DataSnapshot 与形状管理

手工原始 Data、外部文件 Data 和派生 Data 只在准备阶段区分来源：

```text
Document 手工值 ────────────┐
ExternalDataLoader ─────────┼─→ 统一校验/派生准备 → DataSnapshot
Data-only 派生计算 ─────────┘
```

- ExternalDataLoader 继续负责路径、解码、区域映射和文件诊断；Core 不反向依赖 IO。
- Plan 中的 DataLayout 是形状权威。所有来源都使用同一核心校验，实际序列必须符合声明的 dimensions/shape。
- 快照形状不兼容时，数据准备失败并给出诊断，不静默改变 Plan，也不以普通 Reload 修改 Document。
- 文件推导维度、修改数组形状或重新映射模型属于显式结构导入/编辑，必须推进双 revision。
- 时间样本数量、时间位置和数值变化只产生新快照；现有 DIRECT 固定区域映射协议不因统一接口而自动改成形状推断。
- 显式 Reload 只替换后续 Request 使用的快照；已发布 Request 和历史 Run 不变。首版不做自动文件监听或仅凭 mtime 宣称内容一致。

## 5. 统一执行准备与 Plan 重建

所有普通 Run、Live、Interactive、Sensitivity 和 Experiment 使用同一准备入口：

```text
SimulationPlanCacheKey 变化 → 编译新 SimulationPlan
数据来源变化/显式 Reload/相关输入变化 → 准备新 DataSnapshot
建立 Request → 固定 Plan + DataSnapshot + Lookup/Literal/选项
Runner 初始化 → 按固定下标/指针一次绑定
```

- 没有缓存、Document reset 或上次编译失败时仍按无可用 Plan 处理。
- 编译失败、数据准备失败、取消和空数据保持不同诊断。
- 不把所有变化合并为一个大 revision，也不默认对所有文件或模型计算内容哈希。
- 历史 Run 的结果保持不可变；完整差异分析需要的 Plan/Data 内容身份和 `.qdsrun` 扩展另行评审。

## 6. 性能与范围边界

- 纯值/选项编辑和外部内容 Reload 应复用执行 Plan，但仍需支付必要的数据读取、校验和派生准备成本。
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
