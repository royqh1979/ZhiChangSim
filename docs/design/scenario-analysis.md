# What-if / Scenario Analysis 总体设计

状态：产品方向与 External Shock Timeline 术语已确认，Core/UI 仍为候选设计，未排期、未实施。本文是当前权威设计，不授权随 Simulation Assertions、Input Grid 或 Interactive 恢复功能顺带实现。

## 1. 定位：构造可比较的反事实 Case

What-if Analysis 用于回答：**假设基准值不同，或系统在某个时刻受到外部冲击，系统随后如何响应。** 它类似软件工程中的 Scenario Testing/Stress Testing，不是统计假设检验，也不直接证明模型在原有合法运行域内有错。

核心闭环：

```text
提出假设 → 选择基准值与外部冲击 → 执行 → 与基准/其它 Case 比较 → 解释差异
```

与现有能力分工：

- **Model Parameters / Live**：修改运行前固定输入并观察结果。
- **Interactive Simulation**：直接探索当前分支，记录分支局部 Interactive Edit History。
- **What-if / Scenario Analysis**：组合基准值和 External Shock Timeline，保留响应曲线并执行场景检查。
- **Simulation Assertions**：检查一次运行中的行为声明。
- **Input Grid**：遍历合法初始输入组合，check-only、无历史采样，判断各组合是否通过；当前仍暂停讨论必要性。
- **Sensitivity / Monte Carlo**：分别分析参数敏感性和输入/内部随机性导致的分布。

首版通过结构化定义和编辑器实现，不兼容或复刻 Vensim RC STEP/DECAY/CHECK、`:TEST INPUT:`、grace/crossing 等公式语言。

## 2. 单一 Case 模型与术语

分析输入可以独立组合；每次实际执行必须冻结为确定、不可变的 Case：

```text
What-if Case
├─ Baseline Values        基准值
├─ External Shock Timeline 外部冲击时间线
└─ Execution Context      时间/积分设置与实际随机种子
        ↓
      Result / 可选命名 Run
```

- **Baseline Values** 是运行前基准假设，包括无维度 Literal Variable、数值 Stock 初值和数值 Literal Flow。并非所有基准值都是 Stock 初始状态，因此不统称“初始状态”。
- **External Shock Timeline** 是按时间排序的外部冲击事件集合。External 指影响来自模型外部；Stock Shock 是外部事件作用于内部状态，不把 Stock 伪装成外部输入。
- **Execution Context** 包含 initialTime/finalTime、DT、SAVEPER、积分方法和实际随机种子等执行信息。
- **Run** 保存本次实际使用的完整组合及结果，保证来源可追溯；不能只保存对可编辑来源的引用。
- **Interactive Edit History** 是当前交互分支的用户编辑历史，Backward 会截断后续记录；它不是 External Shock Timeline。
- **Replay** 若未来实现，只是从 Run 重建会话的内部过程；**Resume** 是恢复操作。它们都不是 External Shock Timeline 的同义词。

Timeline 可同时包含已经执行、当前时间之后以及回退后仍需保留的事件，因此不使用暗示“均已发生”的 External Shock History 作为长期类型名。

## 3. 初始上下文与外部冲击的组合边界

Baseline Values 与 External Shock Timeline 在分析输入层面分开，支持：

- 相同基准值、不同冲击：比较冲击强度、时机和持续时间。
- 相同冲击、不同基准值：检查同一冲击在不同基础上是否仍有效。
- 有冲击与无冲击：识别冲击本身造成的差异。
- 相同确定性输入、不同随机种子：属于随机实验/Monte Carlo，不默认混入普通 What-if。

分开不等于必须建立独立文件、对象库或场景×输入笛卡尔网格。首版可从当前 Document 或已载入 Run 取得来源，启动时复制并冻结为 Case。来源随后变化不得反向影响已执行 Case。

第 0 步/initialTime 的外部修改仍属于 External Shock Timeline，不折叠进 Baseline Values，以保留真实事件语义。

## 4. 持久 ScenarioDefinition 与 Run 来源

需要重复使用的命名场景可保存为 Document 级 `ScenarioDefinition`，与 Conditional Assertion 一样不进入画布：

```text
ScenarioDefinition
├─ displayName / nameKey
├─ comment
├─ baselineValues：显式 Model Parameters 覆盖
├─ externalShocks：External Shock Timeline
└─ checks：本场景要执行的断言引用
```

- Model 面板在 Assertions 后增加 **Scenarios** 分类，提供 New/Edit/Delete，不创建 View 元素。
- 场景名称在 Scenarios 集合内唯一，不进入普通公式命名空间。
- 场景定义支持 undo/redo 和 QDS 持久化；运行结果不写入 QDS。
- 场景引用 Boundary/Conditional Assertion 时保存明确身份和种类；断言改名同步更新，删除后报告缺失引用，不静默改为“全部断言”。
- 默认选择当前全部活动断言，用户可以只保留与场景相关的检查。

不另建 BaselineCatalog、ExternalShockCatalog 或 ReplayCatalog。Run 是实际执行记录的权威来源，ScenarioDefinition 是用户显式保存的可复用定义，两者职责不同。

## 5. 从现有 Interactive 转换

用户可以先直接探索，再把有价值的操作保存为 External Shock Timeline；结构化编辑器只是该 Timeline 的投影，不要求用户从零编写计划。

转换必须显式进行：

- 来源是当前分支实际保留的 Interactive Edit History，已被 Backward 截断的操作不能恢复或猜测。
- 转换结果保存目标、时间/步骤、外部值和 Hold/Release 语义，不把 Previous value 作为 Timeline 的权威字段。
- Previous value 依赖具体执行路径，场景结果中的执行前值由当前 Case 重新计算。
- 当前 Interactive 与场景动作能力不完全相同；例如 Interactive Stock Hold 不能静默转换为候选规则中不允许的 Stock Hold。转换必须校验并报告不支持项。
- 转换后形成独立 External Shock Timeline，原 Interactive Edit History 的名称、分支截断规则和普通 Interactive 恢复语义不变。

## 6. 基准值与冲击目标

### 6.1 Baseline Values

Case 的执行使用完整 `literalValues`，其中 Model Parameters 只是允许用户调节或扰动的子集，非参数 Literal 是模型固定定义。从当前 Document 或 Run 取得 Baseline Values 时必须保留完整 Literal Values，不能只复制 Model Parameters；命名 ScenarioDefinition 可以只保存用户显式覆盖项，并在执行时与当前默认 Literal Values 合并。

Case 可以在运行前覆盖：

- 无维度数值 Literal Variable；
- 无维度 Stock 的数值 Literal initialEquation；
- 无维度数值 Literal Flow。

语义遵循 [Model Parameters](simulation-inputs.md)：值在初始化前确定，不修改活动 Worker 的不可变 Literal Values，也不是 Interactive 当前值编辑。派生 Stock 初值继续按公式计算，不能通过 Baseline Values 表绕过初始化依赖。

### 6.2 External Shock 目标

首版事件只接受无维度 Stock、Variable、Flow，并明确区分：

- **Input Override**：Variable/Flow 暂时跳过自身公式，使用场景值，表示外部输入或行为覆盖。
- **Stock Shock**：直接替换 Stock 当前状态，之后从该值继续积分；这是显式状态冲击。

数组不以首元素冒充标量。Data、Lookup、Macro、Connector 和仿真配置保留名不能作为事件目标。允许覆盖不表示这些状态在原模型中必然可达；结果始终按反事实 Case 解释，编辑器应显示目标原公式和覆盖区间。

## 7. Set / Hold / Release

首版只提供三种结构化动作，事件值均为有限数值，不含用户公式。

### Set

- 对 Variable/Flow：仅在事件所在当前实际 DT 使用指定值，到下一当前点自动恢复公式。
- 对 Stock：在事件时刻直接设置当前存量，后续积分正常继续，不持续冻结 Stock。

### Hold

- 对 Variable/Flow：从事件时刻开始持续覆盖自身公式，直到对应 Release 或 Case 结束。
- 已存在 Hold 时再次 Hold 表示从该时刻更新覆盖值，不建立嵌套覆盖或需要多次 Release 的栈。
- 活动 Hold 期间不允许对同一目标使用 Set；需要永久改变覆盖值时再次 Hold，需要恢复公式时使用 Release。
- 对 Stock 不提供 Hold，避免隐式抵消全部流入/流出并形成另一种积分语义。

### Release

- 释放指定 Variable/Flow 当前已有的 Hold，从该时刻起恢复原公式。
- 没有活动 Hold 的 Release 属于定义错误，不作为空操作隐藏。
- 公式恢复只影响当前及后续求值，不回放或重置状态函数、Stock、随机流和已经保存的历史。

## 8. 时间、执行顺序与回退

### 8.1 时间网格

- 事件时刻必须位于实际时间网格：`initialTime + k * TIME STEP`，并允许最终短步的 finalTime。
- 首版不在事件处自动拆分 DT、不插值，也不把事件悄悄推迟到下一步；非法时刻在编辑/编译时拒绝。
- 同一目标同一时刻最多一个事件；不同目标可以共享时刻。
- 事件按 time、目标 StateSlot 稳定排序，运行期只推进有序游标，不在每个 DT 扫描全部事件。

### 8.2 当前点协议

无事件时完全复用普通当前点求值。有事件时：

1. 先应用该时刻全部 Set/Hold/Release 和 Stock Shock。
2. 按普通拓扑顺序重算当前点；被覆盖 Variable/Flow 跳过自身公式，下游读取场景值。
3. Stock Shock 后必须重算依赖它的 Variable/Flow、净速率和 K1，不能复用冲击前速率。
4. 当前点达到一致状态后执行场景选择的 Assertions。
5. 按普通 SAVEPER 记录当前点历史，再推进积分。

initialTime 的 Baseline Values 先参与初始化；该时刻事件随后应用并重算当前点，再执行初始断言和采样。finalTime 的事件仍改变最终当前点，但不构造额外 DT。SAVEPER 是否采样不影响事件、状态推进或断言。

### 8.3 Interactive What-if 的回退

External Shock Timeline 是完整方案，不是逐步消费的日志：

- 当前执行到第几步不改变 Timeline。
- Backward 不删除任何后续事件。
- 再次 Forward 时，根据完整 Timeline 应用当前步骤应当生效的事件。
- 已经执行过的事件不会重复追加或重复消费。
- 只有用户显式新增、修改或删除事件才改变方案。
- Hold 集合可由目标步之前的事件前缀推导，但 Timeline 始终保留完整未来定义。
- 回退后的重算使用相同 Baseline Values、Execution Context 和完整 Timeline，不使用 Interactive Edit History 的分支截断规则。

## 9. 场景检查

- 场景复用 Simulation Assertions 的 Boundary/Conditional 定义、纯检查限制、检查点和违例中止语义，不建立第二套条件表达式语言。
- 全局 Assertions 总开关仍需开启；场景只选择本次运行需要执行的已定义断言。
- 首版不提供 RC CHECK、grace period、`:CROSSING:`、`:AT LEAST ONCE:` 或动态期望公式。
- 场景中的检查绑定可提供可选 `Check from` / `Check until` 绝对时间窗口；窗口只控制该场景中何时检查，不修改原断言，也不实现相对于事件的动态时间表达式。
- precondition 为假仍表示未激活；场景报告应区分 Passed、Failed 和 Not exercised，避免“从未触发”被显示为验证通过。
- 违例按现有规则中止当前 Scenario Run；已保存的响应前缀和违例诊断保留。不提供仅警告模式。

## 10. 执行与结果所有权

```text
ScenarioRunRequest
├─ shared_ptr<const SimulationPlan>
├─ immutable What-if Case
├─ initial Baseline Values
├─ External Shock Timeline
├─ assertion settings / selected checks
├─ actual random seed
└─ model/case revision
```

- 编译期把事件目标和 Baseline Values 绑定到 StateSlot；事件只有时间和数值，不在运行期查名、解析或编译公式。
- 复用 Core 私有 SimulationExecution 的初始化、当前点求值、单实际 DT 推进、断言和普通历史采样，不复制 Euler/RK4。
- 一次性 Scenario Runner 不暴露普通 Runner 的公共单步/多步接口。Interactive What-if 可以使用导航和 Checkpoint，但必须保持完整 Timeline，不能复用 Interactive Edit History 的回退截断语义。
- Worker/QThread 支持进度、协作取消、generation 和销毁保护；活动 Request 不读取 Document。
- 同次 Case 使用固定实际随机种子，事件本身不消耗随机数；被覆盖公式中的随机调用在覆盖期间是否跳过由“跳过自身公式”语义自然决定，并必须可重复。
- 结果默认属于 Scenario Analysis 对话框，不进入 namedRuns、lastRun 或 RunCatalog。用户需要长期保留时显式提升为命名 Run，并同时保存 Case 的 Baseline Values、External Shock Timeline、实际随机种子、currentStep 和结果。
- 若允许从活动 Interactive What-if 任意步骤 Take Snapshot，需要同步调整当前仅 stopTime 可保存的普通 Interactive 规则；该 UI 变化在实施前单独审核。

## 11. 界面与操作流程

### 11.1 直接探索

默认路径不增加设置对话框：

```text
调整当前 Model Parameters
→ Start from Initial State
→ Forward / 观察
→ 修改当前值 / Hold
→ 继续或回退
→ Take Snapshot
→ 与其它 Run 比较
```

普通 Interactive 继续使用 Interactive Edit History。只有显式进入 What-if Case 时才使用 External Shock Timeline 的回退规则。

### 11.2 从已有 Run 组合新 Case

候选入口：

```text
Interactive Simulation ▾
  Start from Initial State
  New What-if from Runs...
```

组合对话框只提供两个独立来源，不建立 Replay 管理器：

```text
New What-if Experiment

Baseline inputs:  [Current document / Loaded Run...]
External shocks:  [None / Loaded Run's External Shock Timeline...]

当前时间网格、目标步骤和兼容摘要
[Start] [Cancel]
```

- 不选择 External Shock Timeline 时，从 initialTime 开始。
- 选择 Timeline 时，执行到来源 Case 保存的 currentStep；该步骤的事件已经应用，但尚未执行下一次 Forward。
- 当前 finalTime 必须覆盖目标步骤，否则拒绝，不静默截断。
- 基准值与 Timeline 可以来自不同 Run；启动时复制并冻结，来源 Run 始终不可变。
- 模型公式变化允许作为新假设，但被复用的输入和事件必须能在当前模型中找到合法目标。
- 来源与当前模型的 initialTime、DT、SAVEPER 等时间网格必须兼容；不承诺公式变化后仍得到来源 Run 的旧结果。
- 完成后允许继续 Forward、修改方案或回退；回退不删除未来事件。

### 11.3 编辑器和结果

使用独立模态 Scenario Analysis 对话框，不新增常驻 Dock：

```text
Scenario editor
├─ Scenario 选择/新建/删除
├─ Baseline Values 表
├─ External Shock Timeline：Time、Target、Action、Value
└─ Checks：断言勾选及可选时间窗口

Scenario results
├─ Graph：所选变量的场景响应
├─ Data：只读时间序列表
└─ Checks：Passed / Failed / Not exercised 与违例详情
```

- 事件使用控件选择目标和动作，不要求用户编写赋值或 RC 函数。
- Variable/Flow 覆盖区间以可理解文本显示，例如 `Hold 10…20`、`Set at 10`；Stock Shock 使用独立视觉标识。
- 运行成功后显示 Graph；断言失败时显示 Checks 并保留响应前缀。用户可以切换页面，不自动生成命名 Run。
- 首版不自动执行基准 Run，不生成场景网格，也不把场景曲线静默叠加进所有画布 Chart。

## 12. 持久化与互操作

- QDS 完整保存 ScenarioDefinition、Baseline Values、External Shock Timeline、检查引用和时间窗口；支持 undo/redo 与名称更新。
- `.qdsrun` 对显式保存的 What-if Case 保存实际 Baseline Values、External Shock Timeline、执行设置、实际随机种子和 currentStep；普通 Interactive Run 的 interactiveEditLog 继续使用独立字段，不能互相猜测。
- MDL/XMILE 首版不导出 Scenarios。Vensim Reality Check/RC 函数兼容若未来需要，必须作为独立 I/O 和语义项目评审。
- 场景运行结果默认不持久化；显式提升命名 Run 时才遵循 `.qdsrun` 规则。
- 修改场景不修改普通模型公式；普通模型结构/名称变化按引用关系更新或报告场景失效。

## 13. 测试与 profile 预留

实施时至少覆盖：

- 基准与 Timeline 独立组合、来源不可变、Case 冻结和第 0 步事件。
- Set 单步恢复、Hold/Release 区间、Stock Shock 后续积分、非法 Stock Hold 和无效 Release。
- Backward 保留完整未来 Timeline、重复 Forward 不重复消费、显式编辑才改变方案。
- 初始/最终时刻事件、同刻多目标、同目标冲突、非网格时间、最后短步和 SAVEPER>DT。
- 事件后下游与 K1 重算、状态函数不重置、随机流复现和 Euler/RK4。
- Interactive Edit History 转换、Previous value 不作为权威、不支持动作拒绝及两种历史的 Run 字段隔离。
- 检查时间窗口、Not exercised、违例中止与响应前缀。
- QDS/undo/redo、断言和元素改名/删除、组合对话框、Scenario 编辑器和结果图表。
- Worker 取消、文档替换、销毁顺序、命名 Run 隔离和显式提升。

独立 profile 输出事件游标推进次数、每步覆盖数、断言次数、采样点数、Run 时间和 checksum，证明无逐步事件全表扫描、名称查询或公式解析。场景与普通 Run 同输入无事件时必须逐点一致。Interactive What-if 另测回退后完整 Timeline 重放，验证未来事件不丢失且不增加重复应用。

## 14. 非目标与实施边界

首版不做：场景公式语言、Ramp/Decay 内置动作、相对事件的复杂时间表达式、动态跨越/至少一次检查、场景×输入网格、优化、自动基准比较、数组事件及 Vensim RC 兼容。

实际实施至少分为 Core Case/External Shock Timeline 定义与执行、UI/结果两个独立审核批次；每批完成测试、profile、Release 后 Debug 全量回归后停止等待审核。
