# 仿真执行结构、运行值与数据快照顶层设计

状态：顶层方案已评审，阶段 0 已完成并等待审核，其余阶段尚未实施。当前版本仍将 LookupDefinition 和 DataSeries 固定在 SimulationPlan 中，外部文件内容也未形成独立缓存身份；现阶段行为见 [Lookup 设计](lookup.md)、[Data 与 NA 设计](data-and-na.md) 和 [外部数据设计](external-data.md)。实施计划见 [仿真执行结构与运行值重构计划](../history/2026-12-16-simulation-value-inputs.md)。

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
